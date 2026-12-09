#define _CRT_SECURE_NO_WARNINGS
#include "vcp/diagnostics_session.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>

namespace vcp {
namespace {

constexpr std::size_t kIncidentTextCapacity = DiagnosticsSession::kIncidentTextCapacity;

} // namespace

const char* logSinkStatusName(LogSinkStatus status) noexcept {
    switch (status) {
    case LogSinkStatus::Ok: return "ok";
    case LogSinkStatus::Closed: return "closed";
    case LogSinkStatus::Full: return "full";
    case LogSinkStatus::Failed: return "failed";
    }
    return "failed";
}

bool validLogConfig(const DiagnosticsLogConfig& config) noexcept {
    if (config.max_bytes < 256 || config.max_bytes > (1ull << 32)) {
        return false;
    }
    if (config.rotate_files > 8) {
        return false;
    }
    if (config.flush_interval_us < 100000 || config.flush_interval_us > 300000000ull) {
        return false;
    }
    if (config.pending_capacity < 256 || config.pending_capacity > DiagnosticsSession::kMaxPending) {
        return false;
    }
    return true;
}

bool DiagnosticsSession::configure(const DiagnosticsConfig& diagnostics,
                                   const DiagnosticsLogConfig& log) noexcept {
    if (!validDiagnosticsConfig(diagnostics) || !validLogConfig(log)) {
        return false;
    }
    config_ = diagnostics;
    log_config_ = log;
    if (!recorder_.configure(diagnostics)) {
        return false;
    }
    configured_ = true;
    begun_ = false;
    closed_ = false;
    flush_due_ = false;
    sink_ = nullptr;
    sources_ = SourceAvailability{};
    pending_bytes_ = 0;
    summary_ = DiagnosticsSessionSummary{};
    tool_version_[0] = static_cast<char>(0);
    return true;
}

void DiagnosticsSession::attachSink(DiagnosticLogSink* sink) noexcept {
    sink_ = sink;
}

void DiagnosticsSession::begin(std::uint64_t session_id, std::uint64_t start_us,
                               const char* tool_version) noexcept {
    if (!configured_ || closed_) {
        return;
    }
    session_id_ = session_id;
    start_us_ = start_us;
    recorder_.beginSession(session_id);
    begun_ = true;
    if (tool_version != nullptr) {
        std::snprintf(tool_version_.data(), tool_version_.size(), "%s",
                      tool_version != nullptr ? tool_version : "");
    }
    writeHeader();
    flush_due_ = true;
    last_flush_us_ = start_us;
}

bool DiagnosticsSession::observe(const FrameObservation& frame) noexcept {
    if (!configured_ || !begun_ || closed_) {
        ++summary_.rejected_frames;
        return false;
    }
    ++summary_.frames;
    const bool accepted = recorder_.observe(frame);
    if (!accepted) {
        ++summary_.rejected_frames;
    }
    return accepted;
}

void DiagnosticsSession::service(std::uint64_t now_us) noexcept {
    if (!configured_ || !begun_ || closed_) {
        return;
    }
    if (recorder_.hasCompletedIncident()) {
        drainIncidents(now_us);
    }
    if (pending_bytes_ > 0 && (flush_due_ || now_us - last_flush_us_ >= log_config_.flush_interval_us)) {
        flushPending();
    }
}

std::uint32_t DiagnosticsSession::drainIncidents(std::uint64_t now_us) noexcept {
    if (!configured_ || !begun_ || closed_ || sink_ == nullptr) {
        return 0;
    }
    const std::size_t before = recorder_.incidentCount();
    std::uint32_t written = 0;
    const std::size_t text_capacity = kIncidentTextCapacity;
    std::array<char, kIncidentTextCapacity> buffer{};
    std::size_t index = 0;
    while (index < recorder_.incidentCount() && !recorder_.incident(index).capture_open) {
        const auto needed = writeIncidentText(recorder_.incident(index), buffer.data(),
                                             text_capacity);
        if (needed == 0) {
            ++index;
            continue;
        }
        const std::size_t to_write = std::min(needed, text_capacity - 1);
        if (!queue(buffer.data(), to_write)) {
            ++summary_.blocks_refused;
            break;
        }
        ++written;
        ++summary_.incidents_written;
        ++index;
    }
    const std::size_t released = recorder_.releaseCompletedIncidents();
    summary_.incidents_released += released;
    flush_due_ = true;
    (void)now_us;
    (void)before;
    return written;
}

bool DiagnosticsSession::close(std::uint64_t now_us) noexcept {
    if (closed_) {
        return summary_.closed;
    }
    closed_ = true;
    if (!configured_ || !begun_) {
        summary_.closed = true;
        if (sink_ != nullptr) {
            sink_->close();
        }
        return true;
    }
    // Export every remaining incident, including the ones whose post window is
    // still open: they are partial and the log says so.
    const bool had_open = recorder_.incidentCount() > 0;
    writeAllIncidents(true);
    const std::size_t released = recorder_.releaseAllIncidents();
    summary_.incidents_released += released;
    if (recorder_.incidentCount() > 0) {
        summary_.incidents_left_open = recorder_.incidentCount();
    }
    writeSummaryLine();
    flush_due_ = true;
    const bool flushed = flushPending();
    if (sink_ != nullptr) {
        sink_->close();
    }
    summary_.closed = true;
    summary_.closed_incomplete = !flushed || had_open;
    (void)now_us;
    return flushed;
}

bool DiagnosticsSession::queue(const char* text, std::size_t length) noexcept {
    if (sink_ == nullptr || length == 0) {
        return false;
    }
    std::size_t offset = 0;
    while (offset < length) {
        if (pending_bytes_ >= log_config_.pending_capacity) {
            if (!flushPending()) {
                summary_.bytes_dropped += length - offset;
                ++summary_.blocks_refused;
                return false;
            }
            if (pending_bytes_ >= log_config_.pending_capacity) {
                summary_.bytes_dropped += length - offset;
                ++summary_.blocks_refused;
                return false;
            }
        }
        const std::size_t room = log_config_.pending_capacity - pending_bytes_;
        const std::size_t chunk = std::min(room, length - offset);
        std::memcpy(pending_.data() + pending_bytes_, text + offset, chunk);
        pending_bytes_ += chunk;
        offset += chunk;
    }
    return true;
}

bool DiagnosticsSession::flushPending() noexcept {
    if (sink_ == nullptr || pending_bytes_ == 0) {
        flush_due_ = false;
        return true;
    }
    const std::size_t accepted = sink_->append(pending_.data(), pending_bytes_);
    if (accepted < pending_bytes_) {
        summary_.bytes_dropped += pending_bytes_ - accepted;
        ++summary_.blocks_refused;
        if (accepted > 0) {
            std::memmove(pending_.data(), pending_.data() + accepted,
                         pending_bytes_ - accepted);
            pending_bytes_ -= accepted;
        }
        ++summary_.flush_failures;
        return false;
    }
    if (!sink_->flush()) {
        ++summary_.flush_failures;
        return false;
    }
    summary_.flushes += 1;
    summary_.bytes_written += pending_bytes_;
    pending_bytes_ = 0;
    flush_due_ = false;
    return true;
}

void DiagnosticsSession::writeHeader() noexcept {
    char buffer[1024];
    int written = std::snprintf(buffer, sizeof(buffer),
        "# VanillaCorePlus diagnostics 1 (CORE-048)\\n"
        "session id=%llu start_us=%llu tool=%s\\n"
        "config target_fps=%.3f min_fps=%.3f recovery_fps=%.3f sustain=%u spike_ms=%.3f\\n"
        "config cooldown_us=%llu pre_window_us=%llu post_window_us=%llu warmup=%u max_incidents=%u\\n",
        static_cast<unsigned long long>(session_id_),
        static_cast<unsigned long long>(start_us_),
        tool_version_[0] != static_cast<char>(0) ? tool_version_.data() : "CORE-048",
        config_.target_fps, config_.min_fps, config_.recovery_fps,
        static_cast<unsigned>(config_.sustain_frames), config_.spike_ms,
        static_cast<unsigned long long>(config_.cooldown_us),
        static_cast<unsigned long long>(config_.pre_window_us),
        static_cast<unsigned long long>(config_.post_window_us),
        static_cast<unsigned>(config_.warmup_frames),
        static_cast<unsigned>(config_.max_incidents));
    if (written > 0) {
        queue(buffer, static_cast<std::size_t>(written));
    }
    char source_buffer[1024];
    const std::size_t source_length = writeSourceReport(sources_, source_buffer, sizeof(source_buffer));
    if (source_length > 0) {
        queue(source_buffer, source_length);
    }
}

void DiagnosticsSession::writeSummaryLine() noexcept {
    const auto summary = recorder_.summary();
    char buffer[512];
    const int written = std::snprintf(buffer, sizeof(buffer),
        "summary frames=%llu eligible=%llu suppressed=%llu rejected=%llu samples=%llu\\n"
        "summary p50_ms=%.3f p95_ms=%.3f p99_ms=%.3f max_ms=%.3f\\n"
        "summary incidents=%u created=%llu grouped=%llu dropped=%llu released=%llu\\n"
        "summary unknown streaming=%llu memory=%llu limits=%llu io=%llu lights=%llu content=%llu\\n",
        static_cast<unsigned long long>(summary_.frames),
        static_cast<unsigned long long>(summary.frames_eligible),
        static_cast<unsigned long long>(summary.frames_suppressed),
        static_cast<unsigned long long>(summary_.rejected_frames),
        static_cast<unsigned long long>(summary.samples),
        summary.p50_ms, summary.p95_ms, summary.p99_ms, summary.max_ms,
        summary.incidents, static_cast<unsigned long long>(summary.incidents_created),
        static_cast<unsigned long long>(summary.incidents_grouped),
        static_cast<unsigned long long>(summary.incidents_dropped),
        static_cast<unsigned long long>(summary.incidents_released),
        static_cast<unsigned long long>(summary.unknown_streaming),
        static_cast<unsigned long long>(summary.unknown_memory),
        static_cast<unsigned long long>(summary.unknown_limits),
        static_cast<unsigned long long>(summary.unknown_io),
        static_cast<unsigned long long>(summary.unknown_lights),
        static_cast<unsigned long long>(summary.unknown_content));
    if (written > 0) {
        queue(buffer, static_cast<std::size_t>(written));
    }
}

bool DiagnosticsSession::writeAllIncidents(bool include_open) noexcept {
    std::array<char, kIncidentTextCapacity> buffer{};
    std::size_t index = 0;
    while (index < recorder_.incidentCount()) {
        if (!include_open && recorder_.incident(index).capture_open) {
            ++index;
            continue;
        }
        const auto needed = writeIncidentText(recorder_.incident(index), buffer.data(), kIncidentTextCapacity);
        if (needed > 0) {
            const std::size_t to_write = std::min(needed, kIncidentTextCapacity - 1);
            if (!queue(buffer.data(), to_write)) {
                return false;
            }
        }
        ++index;
    }
    return true;
}

FileLogSink::~FileLogSink() {
    close();
}

bool FileLogSink::open(const char* path, std::uint64_t max_bytes,
                       std::uint32_t rotate_files) noexcept {
    if (path == nullptr || max_bytes < 256 || rotate_files > 8) {
        return false;
    }
    if (file_ != nullptr) {
        close();
    }
    std::snprintf(path_.data(), path_.size(), "%s", path);
    const std::size_t length = std::strlen(path_.data());
    if (length == 0) {
        return false;
    }
    max_bytes_ = max_bytes;
    rotate_files_ = rotate_files;
    bytes_written_ = 0;
    failures_ = 0;
    rotations_ = 0;
    status_ = LogSinkStatus::Ok;
    file_ = std::fopen(path_.data(), "ab");
    if (file_ == nullptr) {
        status_ = LogSinkStatus::Failed;
        return false;
    }
    if (std::fseek(file_, 0, SEEK_END) == 0) {
        const long size = std::ftell(file_);
        if (size > 0) {
            bytes_written_ = static_cast<std::uint64_t>(size);
            if (bytes_written_ >= max_bytes_) {
                if (!rotate()) {
                    status_ = LogSinkStatus::Full;
                }
            }
        }
    }
    return file_ != nullptr;
}

std::size_t FileLogSink::append(const char* data, std::size_t length) noexcept {
    if (data == nullptr || length == 0 || file_ == nullptr || status_ != LogSinkStatus::Ok) {
        return 0;
    }
    if (bytes_written_ + length > max_bytes_) {
        if (rotate_files_ == 0 || !rotate()) {
            status_ = LogSinkStatus::Full;
            return 0;
        }
        if (bytes_written_ + length > max_bytes_) {
            status_ = LogSinkStatus::Full;
            return 0;
        }
    }
    const std::size_t written = std::fwrite(data, 1, length, file_);
    if (written < length) {
        ++failures_;
        status_ = LogSinkStatus::Failed;
    }
    bytes_written_ += written;
    return written;
}

bool FileLogSink::flush() noexcept {
    if (file_ == nullptr) {
        return false;
    }
    if (std::fflush(file_) != 0) {
        ++failures_;
        status_ = LogSinkStatus::Failed;
        return false;
    }
    return true;
}

bool FileLogSink::close() noexcept {
    if (file_ == nullptr) {
        status_ = LogSinkStatus::Closed;
        return true;
    }
    bool ok = true;
    if (std::fflush(file_) != 0) {
        ok = false;
        ++failures_;
        status_ = LogSinkStatus::Failed;
    }
    if (std::fclose(file_) != 0) {
        ok = false;
        ++failures_;
        status_ = LogSinkStatus::Failed;
    }
    file_ = nullptr;
    if (ok) {
        status_ = LogSinkStatus::Closed;
    }
    return ok;
}

bool FileLogSink::rotate() noexcept {
    if (file_ != nullptr) {
        std::fflush(file_);
        std::fclose(file_);
        file_ = nullptr;
    }
    const std::string base(path_.data());
    std::error_code error;
    char buffer[400];
    if (rotate_files_ > 0) {
        std::snprintf(buffer, sizeof(buffer), "%s.%u", base.c_str(),
                      static_cast<unsigned>(rotate_files_));
        std::filesystem::remove(std::filesystem::path(buffer), error);
        for (std::uint32_t index = rotate_files_ - 1; index >= 1; --index) {
            char old_name[400];
            char new_name[400];
            std::snprintf(old_name, sizeof(old_name), "%s.%u", base.c_str(),
                          static_cast<unsigned>(index));
            std::snprintf(new_name, sizeof(new_name), "%s.%u", base.c_str(),
                          static_cast<unsigned>(index + 1));
            std::filesystem::rename(std::filesystem::path(old_name),
                                    std::filesystem::path(new_name), error);
            if (index == 1) {
                break;
            }
        }
        char rotated[400];
        std::snprintf(rotated, sizeof(rotated), "%s.1", base.c_str());
        std::filesystem::rename(std::filesystem::path(base),
                                std::filesystem::path(rotated), error);
    } else {
        std::filesystem::remove(std::filesystem::path(base), error);
    }
    ++rotations_;
    file_ = std::fopen(path_.data(), "wb");
    if (file_ == nullptr) {
        status_ = LogSinkStatus::Failed;
        return false;
    }
    bytes_written_ = 0;
    return true;
}

} // namespace vcp

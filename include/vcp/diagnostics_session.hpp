#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "vcp/diagnostics_sources.hpp"
#include "vcp/game_diagnostics.hpp"

namespace vcp {

// FREEBUFF-CORE-048 — automatic diagnostic session with a bounded log file.
//
// The frame path only measures and detects: it opens no file, writes no byte
// and allocates nothing. Incident blocks are composed from the recorder's fixed
// storage, appended to a fixed in-memory block and flushed at a safe point.
// The caller decides when a safe point exists (menu, load screen, a periodic
// service call). There is no key, no marker and no player action.

enum class LogSinkStatus : std::uint8_t {
    Ok = 0,
    Closed,
    // Byte budget reached and rotation is not possible or not allowed.
    Full,
    // Open, write, flush or rotation failed.
    Failed,
};

const char* logSinkStatusName(LogSinkStatus status) noexcept;

class DiagnosticLogSink {
public:
    virtual ~DiagnosticLogSink() = default;
    // Appends up to `length` bytes. Returns the accepted count: fewer than
    // `length` means the rest was refused (budget or error).
    virtual std::size_t append(const char* data, std::size_t length) noexcept = 0;
    virtual bool flush() noexcept = 0;
    virtual bool close() noexcept = 0;
    virtual LogSinkStatus status() const noexcept = 0;
};

struct DiagnosticsLogConfig {
    // Bytes per file before rotation. 0 is invalid.
    std::uint64_t max_bytes{1u << 20};
    // Previous files kept: 0 refuses new bytes after the budget, 1..8 keep
    // that many rotated files next to the active one.
    std::uint32_t rotate_files{1};
    // Minimum gap between flushes when no incident was written.
    std::uint64_t flush_interval_us{5'000'000};
    // Bytes held in memory before an early flush. Never above kMaxPending.
    std::size_t pending_capacity{16u * 1024u};
};

bool validLogConfig(const DiagnosticsLogConfig& config) noexcept;

struct DiagnosticsSessionSummary {
    std::uint64_t frames{0};
    std::uint64_t rejected_frames{0};
    std::uint64_t incidents_written{0};
    std::uint64_t incidents_released{0};
    std::uint64_t incidents_left_open{0};
    std::uint64_t flushes{0};
    std::uint64_t flush_failures{0};
    std::uint64_t bytes_written{0};
    std::uint64_t bytes_dropped{0};
    std::uint64_t blocks_refused{0};
    bool closed{false};
    // True when close() lost pending bytes or a capture window was still open.
    bool closed_incomplete{false};
};

class DiagnosticsSession {
public:
    static constexpr std::size_t kMaxPending = 32u * 1024u;
    static constexpr std::size_t kIncidentTextCapacity = 8192;

    // Rejects an invalid pair without changing the current configuration and
    // without touching the sink.
    bool configure(const DiagnosticsConfig& diagnostics,
                   const DiagnosticsLogConfig& log) noexcept;
    bool configured() const noexcept { return configured_; }

    // The sink stays owned by the caller and must outlive the session.
    void attachSink(DiagnosticLogSink* sink) noexcept;
    void attachSources(const SourceAvailability& sources) noexcept {
        sources_ = sources;
    }

    // Writes the session header on the next flush. Safe to call once.
    void begin(std::uint64_t session_id, std::uint64_t start_us,
               const char* tool_version) noexcept;

    // Frame path. No I/O, no allocation.
    bool observe(const FrameObservation& frame) noexcept;

    // Safe point: exports closed incidents and flushes when due.
    void service(std::uint64_t now_us) noexcept;

    // Exports every incident whose post window closed, then frees the slots so
    // a long session reuses the same 16 records. Returns the count written.
    std::uint32_t drainIncidents(std::uint64_t now_us) noexcept;

    // Final export, summary line, flush and close. Idempotent.
    bool close(std::uint64_t now_us) noexcept;

    bool active() const noexcept { return configured_ && sink_ != nullptr; }
    const DiagnosticsSessionSummary& summary() const noexcept { return summary_; }
    DiagnosticRecorder& recorder() noexcept { return recorder_; }
    const DiagnosticRecorder& recorder() const noexcept { return recorder_; }
    const DiagnosticsLogConfig& logConfig() const noexcept { return log_config_; }

private:
    bool queue(const char* text, std::size_t length) noexcept;
    bool flushPending() noexcept;
    void writeHeader() noexcept;
    void writeSummaryLine() noexcept;
    bool writeAllIncidents(bool include_open) noexcept;

    DiagnosticsConfig config_{};
    DiagnosticsLogConfig log_config_{};
    SourceAvailability sources_{};
    DiagnosticRecorder recorder_{};
    DiagnosticLogSink* sink_{nullptr};
    DiagnosticsSessionSummary summary_{};
    bool configured_{false};
    bool begun_{false};
    bool closed_{false};
    bool flush_due_{false};
    std::uint64_t session_id_{0};
    std::uint64_t start_us_{0};
    std::uint64_t last_flush_us_{0};
    std::size_t pending_bytes_{0};
    std::array<char, kMaxPending> pending_{};
    std::array<char, 96> tool_version_{};
};

// File sink with rotation. Opens in append mode, so a log left by a crash stays
// readable and the next run adds a new session header. stdio is used on
// purpose: it works on Windows and on the host, and the caller keeps control of
// when flush() runs.
class FileLogSink final : public DiagnosticLogSink {
public:
    static constexpr std::size_t kPathCapacity = 320;

    FileLogSink() = default;
    ~FileLogSink() override;
    FileLogSink(const FileLogSink&) = delete;
    FileLogSink& operator=(const FileLogSink&) = delete;

    bool open(const char* path, std::uint64_t max_bytes,
              std::uint32_t rotate_files) noexcept;
    bool isOpen() const noexcept { return file_ != nullptr; }

    std::size_t append(const char* data, std::size_t length) noexcept override;
    bool flush() noexcept override;
    bool close() noexcept override;
    LogSinkStatus status() const noexcept override { return status_; }

    std::uint64_t bytesWritten() const noexcept { return bytes_written_; }
    std::uint64_t writeFailures() const noexcept { return failures_; }
    std::uint32_t rotations() const noexcept { return rotations_; }
    const char* path() const noexcept { return path_.data(); }

private:
    bool rotate() noexcept;
    std::FILE* file_{nullptr};
    std::array<char, kPathCapacity> path_{};
    std::uint64_t max_bytes_{0};
    std::uint64_t bytes_written_{0};
    std::uint64_t failures_{0};
    std::uint32_t rotate_files_{0};
    std::uint32_t rotations_{0};
    LogSinkStatus status_{LogSinkStatus::Closed};
};

} // namespace vcp

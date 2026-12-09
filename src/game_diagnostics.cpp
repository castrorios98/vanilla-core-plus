#include "vcp/game_diagnostics.hpp"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace vcp {
namespace {

constexpr std::size_t kIncidentKinds = static_cast<std::size_t>(IncidentKind::Count);

std::size_t percentileIndex(double percentile, std::size_t count) noexcept {
    const auto rank = static_cast<std::size_t>(std::ceil(percentile * count));
    return rank == 0 ? 0 : rank - 1;
}

// floor(percent% of total) without overflowing the multiplication.
std::uint64_t percentOf(std::uint64_t total, std::uint8_t percent) noexcept {
    return (total / 100u) * percent + ((total % 100u) * percent) / 100u;
}

void addToBucket(CaptureBucket& bucket, const FrameSample& sample) noexcept {
    if (bucket.frames == 0) {
        bucket.first_us = sample.time_us;
        bucket.min_ms = sample.frame_ms;
        bucket.max_ms = sample.frame_ms;
    } else {
        bucket.min_ms = std::min(bucket.min_ms, sample.frame_ms);
        bucket.max_ms = std::max(bucket.max_ms, sample.frame_ms);
    }
    bucket.last_us = sample.time_us;
    bucket.sum_ms += sample.frame_ms;
    ++bucket.frames;
}

struct TextWriter {
    char* out{nullptr};
    std::size_t capacity{0};
    std::size_t used{0};

    void print(const char* format, ...) noexcept {
        char buffer[256];
        va_list args;
        va_start(args, format);
        const int written = std::vsnprintf(buffer, sizeof(buffer), format, args);
        va_end(args);
        if (written <= 0) {
            return;
        }
        const auto length = static_cast<std::size_t>(
            std::min(written, static_cast<int>(sizeof(buffer) - 1)));
        if (out != nullptr && used + length < capacity) {
            std::memcpy(out + used, buffer, length);
        }
        used += length;
    }

    void terminate() noexcept {
        if (out != nullptr && capacity > 0) {
            out[used < capacity ? used : capacity - 1] = '\0';
        }
    }
};

void writeBucket(TextWriter& text, const char* side, std::size_t index,
                 const CaptureBucket& bucket) noexcept {
    if (bucket.frames == 0) {
        return;
    }
    text.print("bucket side=%s index=%zu frames=%u min_ms=%.3f max_ms=%.3f avg_ms=%.3f "
               "first_us=%llu last_us=%llu\n",
               side, index, static_cast<unsigned>(bucket.frames), bucket.min_ms,
               bucket.max_ms, bucket.sum_ms / bucket.frames,
               static_cast<unsigned long long>(bucket.first_us),
               static_cast<unsigned long long>(bucket.last_us));
}

} // namespace

const char* metricClassName(MetricClass value) noexcept {
    switch (value) {
    case MetricClass::Observed:
        return "observed";
    case MetricClass::Inferred:
        return "inferred";
    case MetricClass::NotObservable:
        return "not_observable";
    }
    return "not_observable";
}

const char* incidentKindName(IncidentKind kind) noexcept {
    switch (kind) {
    case IncidentKind::FrametimeSpikes:
        return "FrametimeSpikes";
    case IncidentKind::SustainedLowFps:
        return "SustainedLowFps";
    case IncidentKind::StreamingQueuePressure:
        return "StreamingQueuePressure";
    case IncidentKind::StreamingStall:
        return "StreamingStall";
    case IncidentKind::MemoryPressure:
        return "MemoryPressure";
    case IncidentKind::LimitPressure:
        return "LimitPressure";
    case IncidentKind::IoStall:
        return "IoStall";
    case IncidentKind::LightPressure:
        return "LightPressure";
    case IncidentKind::ContentDeficit:
        return "ContentDeficit";
    case IncidentKind::Count:
        break;
    }
    return "Unknown";
}

MetricClass incidentMetricClass(IncidentKind kind) noexcept {
    switch (kind) {
    case IncidentKind::MemoryPressure:
    case IncidentKind::LightPressure:
    case IncidentKind::ContentDeficit:
        return MetricClass::Inferred;
    case IncidentKind::Count:
        return MetricClass::NotObservable;
    default:
        return MetricClass::Observed;
    }
}

bool validDiagnosticsConfig(const DiagnosticsConfig& config) noexcept {
    const bool basic = std::isfinite(config.target_fps) &&
                       std::isfinite(config.min_fps) &&
                       std::isfinite(config.recovery_fps) &&
                       std::isfinite(config.spike_ms);
    if (!basic) {
        return false;
    }
    if (config.target_fps < 1.0 || config.target_fps > 1000.0) {
        return false;
    }
    if (config.min_fps <= 0.0 || config.min_fps >= config.target_fps) {
        return false;
    }
    if (config.recovery_fps < config.min_fps || config.recovery_fps > config.target_fps) {
        return false;
    }
    if (config.sustain_frames < 1 || config.sustain_frames > 600) {
        return false;
    }
    // A spike threshold at or below the frame budget would flag every frame.
    if (config.spike_ms <= 1000.0 / config.target_fps || config.spike_ms > 5000.0) {
        return false;
    }
    if (config.spike_repeats < 1 || config.spike_repeats > 60) {
        return false;
    }
    if (config.spike_window_frames < config.spike_repeats ||
        config.spike_window_frames > 3600) {
        return false;
    }
    if (config.cooldown_us > 120'000'000ull) {
        return false;
    }
    if (config.pre_window_us > 60'000'000ull || config.post_window_us > 60'000'000ull) {
        return false;
    }
    if (config.warmup_frames > 3600) {
        return false;
    }
    if (config.max_incidents < 1 || config.max_incidents > DiagnosticRecorder::kMaxIncidents) {
        return false;
    }
    if (config.streaming_queue_limit < 1 || config.streaming_queue_limit > 4096) {
        return false;
    }
    if (config.streaming_sustain_frames < 1 || config.streaming_sustain_frames > 600 ||
        config.stall_sustain_frames < 1 || config.stall_sustain_frames > 600 ||
        config.memory_sustain_frames < 1 || config.memory_sustain_frames > 600 ||
        config.io_sustain_frames < 1 || config.io_sustain_frames > 600 ||
        config.lights_sustain_frames < 1 || config.lights_sustain_frames > 600 ||
        config.content_sustain_frames < 1 || config.content_sustain_frames > 3600) {
        return false;
    }
    if (config.streaming_stall_us < 10'000 || config.streaming_stall_us > 10'000'000) {
        return false;
    }
    if (config.memory_pressure_percent < 50 || config.memory_pressure_percent > 100) {
        return false;
    }
    if (config.limit_denial_events < 1 || config.limit_denial_events > 1000) {
        return false;
    }
    if (config.io_stall_us < 10'000 || config.io_stall_us > 10'000'000) {
        return false;
    }
    if (config.lights_pressure_percent < 50 || config.lights_pressure_percent > 100) {
        return false;
    }
    return true;
}

bool DiagnosticRecorder::configure(const DiagnosticsConfig& config) noexcept {
    if (!validDiagnosticsConfig(config)) {
        return false;
    }
    config_ = config;
    configured_ = true;
    session_id_ = 0;
    sequence_ = 0;
    last_time_us_ = 0;
    has_sample_ = false;
    tail_ = {};
    tail_next_ = 0;
    tail_count_ = 0;
    eligible_ms_ = {};
    eligible_next_ = 0;
    eligible_count_ = 0;
    bucket_ = CaptureBucket{};
    bucket_open_ = false;
    bucket_start_us_ = 0;
    pre_ = {};
    pre_next_ = 0;
    pre_count_ = 0;
    incidents_ = {};
    incident_count_ = 0;
    last_index_.fill(kNoIncident);
    last_fire_us_.fill(0);
    low_run_ = 0;
    recovery_run_ = 0;
    low_active_ = false;
    spike_sequence_ = {};
    spike_next_ = 0;
    spike_count_ = 0;
    queue_run_ = 0;
    stall_run_ = 0;
    memory_run_ = 0;
    io_run_ = 0;
    lights_run_ = 0;
    content_run_ = 0;
    last_denied_models_ = 0;
    last_denied_textures_ = 0;
    denied_known_ = false;
    frames_eligible_ = 0;
    frames_suppressed_ = 0;
    rejected_samples_ = 0;
    incidents_created_ = 0;
    incidents_grouped_ = 0;
    incidents_dropped_ = 0;
    unknown_streaming_ = 0;
    unknown_memory_ = 0;
    unknown_limits_ = 0;
    unknown_io_ = 0;
    unknown_lights_ = 0;
    unknown_content_ = 0;
    return true;
}

void DiagnosticRecorder::beginSession(std::uint64_t session_id) noexcept {
    session_id_ = session_id;
}

void DiagnosticRecorder::pushTail(const FrameSample& sample) noexcept {
    tail_[tail_next_] = sample;
    tail_next_ = (tail_next_ + 1) % kTailSamples;
    if (tail_count_ < kTailSamples) {
        ++tail_count_;
    }
}

void DiagnosticRecorder::pushMask(double milliseconds) noexcept {
    eligible_ms_[eligible_next_] = static_cast<float>(milliseconds);
    eligible_next_ = (eligible_next_ + 1) % kSampleCapacity;
    if (eligible_count_ < kSampleCapacity) {
        ++eligible_count_;
    }
}

void DiagnosticRecorder::openBucket(std::uint64_t now_us) noexcept {
    bucket_ = CaptureBucket{};
    bucket_start_us_ = now_us;
    bucket_open_ = true;
}

void DiagnosticRecorder::finalizeBucket(std::uint64_t now_us) noexcept {
    if (!bucket_open_) {
        return;
    }
    if (bucket_.frames > 0) {
        pre_[pre_next_] = bucket_;
        pre_next_ = (pre_next_ + 1) % kPreBuckets;
        if (pre_count_ < kPreBuckets) {
            ++pre_count_;
        }
    }
    openBucket(now_us);
}

void DiagnosticRecorder::advanceCaptures(std::uint64_t now_us,
                                         const FrameSample* sample) noexcept {
    for (std::size_t index = 0; index < incident_count_; ++index) {
        auto& incident = incidents_[index];
        if (!incident.capture_open) {
            continue;
        }
        if (incident.after_bucket_start_us == 0) {
            incident.after_bucket_start_us = now_us;
        }
        if (sample != nullptr) {
            addToBucket(incident.after_current, *sample);
        }
        if (now_us - incident.after_bucket_start_us >= kBucketSpanUs) {
            if (incident.after_current.frames > 0) {
                if (incident.post_buckets < kPostBuckets) {
                    incident.after[incident.post_buckets++] = incident.after_current;
                } else {
                    incident.capture_truncated = true;
                }
            }
            incident.after_current = CaptureBucket{};
            incident.after_bucket_start_us = now_us;
        }
        if (now_us - incident.onset_us >= config_.post_window_us) {
            if (incident.after_current.frames > 0) {
                if (incident.post_buckets < kPostBuckets) {
                    incident.after[incident.post_buckets++] = incident.after_current;
                } else {
                    incident.capture_truncated = true;
                }
            }
            incident.after_current = CaptureBucket{};
            incident.capture_open = false;
        }
    }
}

void DiagnosticRecorder::resetRuns() noexcept {
    low_run_ = 0;
    recovery_run_ = 0;
    queue_run_ = 0;
    stall_run_ = 0;
    memory_run_ = 0;
    io_run_ = 0;
    lights_run_ = 0;
    content_run_ = 0;
}

void DiagnosticRecorder::fire(IncidentKind kind, double trigger, double threshold,
                              double /*frame_ms*/, std::uint64_t now_us) noexcept {
    const auto slot = static_cast<std::size_t>(kind);
    if (slot >= kIncidentKinds) {
        return;
    }
    // Group a repeat of the same kind inside the cooldown: one entry with a
    // counter, not a repeated log line.
    if (last_index_[slot] != kNoIncident && now_us >= last_fire_us_[slot] &&
        now_us - last_fire_us_[slot] < config_.cooldown_us) {
        auto& previous = incidents_[last_index_[slot]];
        ++previous.occurrences;
        previous.last_seen_us = now_us;
        previous.trigger_value = std::max(previous.trigger_value, trigger);
        last_fire_us_[slot] = now_us;
        ++incidents_grouped_;
        return;
    }

    if (incident_count_ >= config_.max_incidents) {
        ++incidents_dropped_;
        return;
    }

    auto& incident = incidents_[incident_count_];
    incident = DiagnosticIncident{};
    incident.kind = kind;
    incident.metric_class = incidentMetricClass(kind);
    incident.session_id = session_id_;
    incident.onset_us = now_us;
    incident.last_seen_us = now_us;
    incident.occurrences = 1;
    incident.trigger_value = trigger;
    incident.threshold_value = threshold;

    const std::size_t wanted_pre = std::min<std::size_t>(
        static_cast<std::size_t>(config_.pre_window_us / kBucketSpanUs), kPreBuckets);
    const std::size_t copied_pre = std::min(pre_count_, wanted_pre);
    const std::size_t start = (pre_next_ + kPreBuckets - copied_pre) % kPreBuckets;
    for (std::size_t i = 0; i < copied_pre; ++i) {
        incident.before[i] = pre_[(start + i) % kPreBuckets];
    }
    incident.pre_buckets = static_cast<std::uint8_t>(copied_pre);
    if (copied_pre < wanted_pre) {
        incident.capture_truncated = true;
    }

    const std::size_t copied_tail = std::min(tail_count_, kTailSamples);
    const std::size_t tail_start = (tail_next_ + kTailSamples - copied_tail) % kTailSamples;
    for (std::size_t i = 0; i < copied_tail; ++i) {
        incident.tail[i] = tail_[(tail_start + i) % kTailSamples];
    }
    incident.tail_samples = static_cast<std::uint8_t>(copied_tail);

    incident.after_bucket_start_us = 0;
    incident.capture_open = config_.post_window_us > 0;
    last_index_[slot] = incident_count_;
    last_fire_us_[slot] = now_us;
    ++incident_count_;
    ++incidents_created_;
}

void DiagnosticRecorder::evaluateFrametime(double frame_ms,
                                           std::uint64_t now_us) noexcept {
    const double slow_budget = 1000.0 / config_.min_fps;
    if (frame_ms > slow_budget) {
        if (low_run_ < 0xFFFF) {
            ++low_run_;
        }
        recovery_run_ = 0;
        if (!low_active_ && low_run_ >= config_.sustain_frames) {
            fire(IncidentKind::SustainedLowFps, 1000.0 / frame_ms, config_.min_fps,
                 frame_ms, now_us);
            low_active_ = true;
            low_run_ = 0;
        }
    } else {
        low_run_ = 0;
        if (low_active_) {
            if (frame_ms <= 1000.0 / config_.recovery_fps) {
                if (recovery_run_ < 0xFFFF) {
                    ++recovery_run_;
                }
                if (recovery_run_ >= config_.sustain_frames) {
                    low_active_ = false;
                    recovery_run_ = 0;
                }
            } else {
                recovery_run_ = 0;
            }
        }
    }

    // A single long frame is normal on HDD (one disk read, one model). Spikes
    // become an incident only when they repeat inside the short window, or when
    // another detector shows pressure on the same kind of frames.
    if (frame_ms >= config_.spike_ms) {
        spike_sequence_[spike_next_] = sequence_;
        spike_next_ = (spike_next_ + 1) % kSpikeHistory;
        if (spike_count_ < kSpikeHistory) {
            ++spike_count_;
        }
        std::size_t in_window = 0;
        for (std::size_t i = 0; i < spike_count_; ++i) {
            const auto stored = spike_sequence_[i];
            if (stored != 0 && sequence_ - stored <= config_.spike_window_frames) {
                ++in_window;
            }
        }
        if (in_window >= config_.spike_repeats) {
            fire(IncidentKind::FrametimeSpikes, frame_ms, config_.spike_ms, frame_ms,
                 now_us);
        }
    }
}

void DiagnosticRecorder::evaluateStreaming(const FrameObservation& frame) noexcept {
    if (!frame.streaming_known) {
        ++unknown_streaming_;
        queue_run_ = 0;
        stall_run_ = 0;
        return;
    }
    if (frame.stream_queue >= config_.streaming_queue_limit) {
        if (queue_run_ < 0xFFFF) {
            ++queue_run_;
        }
        if (queue_run_ >= config_.streaming_sustain_frames) {
            fire(IncidentKind::StreamingQueuePressure, frame.stream_queue,
                 config_.streaming_queue_limit, frame.frame_ms, frame.now_us);
            queue_run_ = 0;
        }
    } else {
        queue_run_ = 0;
    }

    if (frame.stream_oldest_us >= config_.streaming_stall_us) {
        if (stall_run_ < 0xFFFF) {
            ++stall_run_;
        }
        if (stall_run_ >= config_.stall_sustain_frames) {
            fire(IncidentKind::StreamingStall, frame.stream_oldest_us / 1000.0,
                 config_.streaming_stall_us / 1000.0, frame.frame_ms, frame.now_us);
            stall_run_ = 0;
        }
    } else {
        stall_run_ = 0;
    }
}

void DiagnosticRecorder::evaluateMemory(const FrameObservation& frame) noexcept {
    if (!frame.memory_known || frame.stream_budget_bytes == 0) {
        ++unknown_memory_;
        memory_run_ = 0;
        return;
    }
    if (frame.stream_bytes >=
        percentOf(frame.stream_budget_bytes, config_.memory_pressure_percent)) {
        if (memory_run_ < 0xFFFF) {
            ++memory_run_;
        }
        if (memory_run_ >= config_.memory_sustain_frames) {
            fire(IncidentKind::MemoryPressure,
                 static_cast<double>(frame.stream_bytes) / (1024.0 * 1024.0),
                 static_cast<double>(frame.stream_budget_bytes) *
                     config_.memory_pressure_percent / 100.0 / (1024.0 * 1024.0),
                 frame.frame_ms, frame.now_us);
            memory_run_ = 0;
        }
    } else {
        memory_run_ = 0;
    }
}

void DiagnosticRecorder::evaluateLimits(const FrameObservation& frame) noexcept {
    if (!frame.limits_known) {
        ++unknown_limits_;
        denied_known_ = false;
        return;
    }
    // A drop in the counters means a level load or a reset: rebase instead of
    // reporting a huge negative or positive delta.
    if (!denied_known_ || frame.denied_models < last_denied_models_ ||
        frame.denied_textures < last_denied_textures_) {
        last_denied_models_ = frame.denied_models;
        last_denied_textures_ = frame.denied_textures;
        denied_known_ = true;
        return;
    }
    const std::uint64_t delta_models = frame.denied_models - last_denied_models_;
    const std::uint64_t delta_textures = frame.denied_textures - last_denied_textures_;
    last_denied_models_ = frame.denied_models;
    last_denied_textures_ = frame.denied_textures;
    const std::uint64_t delta = delta_models + delta_textures;
    if (delta >= config_.limit_denial_events) {
        fire(IncidentKind::LimitPressure, static_cast<double>(delta),
             config_.limit_denial_events, frame.frame_ms, frame.now_us);
    }
}

void DiagnosticRecorder::evaluateIo(const FrameObservation& frame) noexcept {
    if (!frame.io_known) {
        ++unknown_io_;
        io_run_ = 0;
        return;
    }
    if (frame.io_wait_us >= config_.io_stall_us) {
        if (io_run_ < 0xFFFF) {
            ++io_run_;
        }
        if (io_run_ >= config_.io_sustain_frames) {
            fire(IncidentKind::IoStall, frame.io_wait_us / 1000.0,
                 config_.io_stall_us / 1000.0, frame.frame_ms, frame.now_us);
            io_run_ = 0;
        }
    } else {
        io_run_ = 0;
    }
}

void DiagnosticRecorder::evaluateLights(const FrameObservation& frame) noexcept {
    if (!frame.lights_known || frame.lights_capacity == 0) {
        ++unknown_lights_;
        lights_run_ = 0;
        return;
    }
    if (frame.lights_active >=
        percentOf(frame.lights_capacity, config_.lights_pressure_percent)) {
        if (lights_run_ < 0xFFFF) {
            ++lights_run_;
        }
        if (lights_run_ >= config_.lights_sustain_frames) {
            fire(IncidentKind::LightPressure, frame.lights_active,
                 static_cast<double>(percentOf(frame.lights_capacity, config_.lights_pressure_percent)),
                 frame.frame_ms, frame.now_us);
            lights_run_ = 0;
        }
    } else {
        lights_run_ = 0;
    }
}

void DiagnosticRecorder::evaluateContent(const FrameObservation& frame) noexcept {
    if (!frame.content_known) {
        ++unknown_content_;
        content_run_ = 0;
        return;
    }
    const bool models_short = frame.models_expected > frame.models_available;
    const bool textures_short = frame.textures_expected > frame.textures_available;
    if (!models_short && !textures_short) {
        content_run_ = 0;
        return;
    }
    // The counts are supplied; a visible defect is not proven. This is why the
    // incident is Inferred and why the deficit must persist: normal streaming
    // resolves a shortfall within a few seconds.
    if (content_run_ < 0xFFFF) {
        ++content_run_;
    }
    if (content_run_ >= config_.content_sustain_frames) {
        const std::uint32_t missing_models =
            models_short ? frame.models_expected - frame.models_available : 0;
        const std::uint32_t missing_textures =
            textures_short ? frame.textures_expected - frame.textures_available : 0;
        fire(IncidentKind::ContentDeficit, missing_models + missing_textures, 0.0,
             frame.frame_ms, frame.now_us);
        content_run_ = 0;
    }
}

bool DiagnosticRecorder::observe(const FrameObservation& frame) noexcept {
    if (!configured_) {
        return false;
    }
    if (!std::isfinite(frame.frame_ms) || frame.frame_ms <= 0.0) {
        ++rejected_samples_;
        return false;
    }
    if (has_sample_ && frame.now_us < last_time_us_) {
        ++rejected_samples_;
        return false;
    }
    last_time_us_ = frame.now_us;
    has_sample_ = true;
    ++sequence_;

    FrameSample sample{};
    sample.sequence = sequence_;
    sample.time_us = frame.now_us;
    sample.frame_ms = static_cast<float>(frame.frame_ms);
    sample.context = frame.context;
    sample.position_known = frame.position_known;
    sample.x = frame.x;
    sample.y = frame.y;
    sample.z = frame.z;
    pushTail(sample);

    if (!bucket_open_) {
        openBucket(frame.now_us);
    }
    addToBucket(bucket_, sample);
    if (frame.now_us - bucket_start_us_ >= kBucketSpanUs) {
        finalizeBucket(frame.now_us);
    }

    advanceCaptures(frame.now_us, &sample);

    // Context frames still appear in the captured window; they never vote.
    if (frame.context != kContextNone || sequence_ <= config_.warmup_frames) {
        ++frames_suppressed_;
        resetRuns();
        return true;
    }

    ++frames_eligible_;
    pushMask(frame.frame_ms);
    evaluateFrametime(frame.frame_ms, frame.now_us);
    evaluateStreaming(frame);
    evaluateMemory(frame);
    evaluateLimits(frame);
    evaluateIo(frame);
    evaluateLights(frame);
    evaluateContent(frame);
    return true;
}

std::size_t DiagnosticRecorder::releaseCompletedIncidents() noexcept {
    std::size_t released = 0;
    while (released < incident_count_ && !incidents_[released].capture_open) {
        ++released;
    }
    if (released == 0) {
        return 0;
    }
    for (std::size_t index = released; index < incident_count_; ++index) {
        incidents_[index - released] = incidents_[index];
    }
    incident_count_ -= released;
    for (auto& slot : last_index_) {
        if (slot == kNoIncident) {
            continue;
        }
        if (slot < released) {
            slot = kNoIncident;
        } else {
            slot -= released;
        }
    }
    incidents_released_ += released;
    return released;
}

std::size_t DiagnosticRecorder::releaseAllIncidents() noexcept {
    const std::size_t released = incident_count_;
    if (released == 0) {
        return 0;
    }
    incident_count_ = 0;
    last_index_.fill(kNoIncident);
    incidents_released_ += released;
    return released;
}

void DiagnosticRecorder::advance(std::uint64_t now_us) noexcept {
    if (!configured_ || !has_sample_ || now_us < last_time_us_) {
        return;
    }
    last_time_us_ = now_us;
    if (bucket_open_ && now_us - bucket_start_us_ >= kBucketSpanUs) {
        finalizeBucket(now_us);
    }
    advanceCaptures(now_us, nullptr);
}

DiagnosticsSummary DiagnosticRecorder::summary() const noexcept {
    DiagnosticsSummary result{};
    result.frames_eligible = frames_eligible_;
    result.frames_suppressed = frames_suppressed_;
    result.samples = eligible_count_;
    result.rejected_samples = rejected_samples_;
    result.incidents = static_cast<std::uint32_t>(incident_count_);
    result.incidents_created = incidents_created_;
    result.incidents_grouped = incidents_grouped_;
    result.incidents_dropped = incidents_dropped_;
    result.incidents_released = incidents_released_;
    result.unknown_streaming = unknown_streaming_;
    result.unknown_memory = unknown_memory_;
    result.unknown_limits = unknown_limits_;
    result.unknown_io = unknown_io_;
    result.unknown_lights = unknown_lights_;
    result.unknown_content = unknown_content_;

    for (std::size_t i = 0; i < incident_count_; ++i) {
        if (incidents_[i].capture_open) {
            ++result.captures_open;
        }
    }

    if (eligible_count_ == 0) {
        return result;
    }
    std::array<float, kSampleCapacity> sorted{};
    for (std::size_t i = 0; i < eligible_count_; ++i) {
        sorted[i] = eligible_ms_[i];
    }
    std::sort(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(eligible_count_));
    result.p50_ms = sorted[percentileIndex(0.50, eligible_count_)];
    result.p95_ms = sorted[percentileIndex(0.95, eligible_count_)];
    result.p99_ms = sorted[percentileIndex(0.99, eligible_count_)];
    result.max_ms = sorted[eligible_count_ - 1];
    return result;
}

std::size_t writeIncidentText(const DiagnosticIncident& incident, char* out,
                              std::size_t capacity) noexcept {
    TextWriter text{out, capacity, 0};
    text.print("incident kind=%s class=%s session=%llu onset_us=%llu last_us=%llu "
               "occurrences=%u trigger=%.3f threshold=%.3f pre_buckets=%u "
               "post_buckets=%u capture=%s%s\n",
               incidentKindName(incident.kind), metricClassName(incident.metric_class),
               static_cast<unsigned long long>(incident.session_id),
               static_cast<unsigned long long>(incident.onset_us),
               static_cast<unsigned long long>(incident.last_seen_us),
               static_cast<unsigned>(incident.occurrences), incident.trigger_value,
               incident.threshold_value, static_cast<unsigned>(incident.pre_buckets),
               static_cast<unsigned>(incident.post_buckets),
               incident.capture_open ? "open" : "complete",
               incident.capture_truncated ? " truncated" : "");
    for (std::size_t i = 0; i < DiagnosticRecorder::kPreBuckets; ++i) {
        writeBucket(text, "before", i, incident.before[i]);
    }
    for (std::size_t i = 0; i < DiagnosticRecorder::kPostBuckets; ++i) {
        writeBucket(text, "after", i, incident.after[i]);
    }
    for (std::size_t i = 0; i < incident.tail_samples; ++i) {
        const auto& sample = incident.tail[i];
        text.print("tail seq=%llu time_us=%llu frame_ms=%.3f context=%u pos=%s %.2f %.2f %.2f\n",
                   static_cast<unsigned long long>(sample.sequence),
                   static_cast<unsigned long long>(sample.time_us), sample.frame_ms,
                   static_cast<unsigned>(sample.context),
                   sample.position_known ? "known" : "unavailable",
                   static_cast<double>(sample.x), static_cast<double>(sample.y),
                   static_cast<double>(sample.z));
    }
    text.terminate();
    return text.used;
}

} // namespace vcp

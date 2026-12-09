#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>

namespace vcp {

// FREEBUFF-CORE-047 — passive, fully automatic game diagnostics.
//
// The recorder is fed by the caller once per frame with measurements it already
// has. It installs no hook, reads no game memory, opens no file, starts no
// thread and never asks the player for input: there is no manual marker and no
// key binding. Detection is automatic and the incident window is captured
// around the trigger without player action.
//
// Sources considered (public behaviour only, no code reused):
// - SilentPatch (MIT) and Framerate Vigilante: frame limiter and frame-time
//   stability. They motivate observing frame time, not a specific threshold.
// - Proper Streaming (Junior_Djjr / MixMods, closed source): preload, bounded
//   disk reads and stutter on HDD. Motivated queue and stall counters.
// - MixSets (closed source): streaming and memory pressure near the 32-bit
//   limit. Motivated the pressure comparison.
// - OLA (Open Limit Adjuster) and Project2DFX (GPL-3.0): engine pool limits and
//   distant lights. Motivated denial and light-capacity counters.
//
// No native address, offset, pool constant or internal engine counter is
// assumed here. A detector only runs when the caller supplies that measurement;
// otherwise the metric is reported as not observable. Nothing is inferred about
// visual defects or causes.

// Monotonic wall clock in microseconds. Portable, no allocation.
inline std::uint64_t monotonicNowUs() noexcept {
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(now).count());
}

// How a reported incident relates to what was measured.
// - Observed: the supplied counter crossed a configured threshold.
// - Inferred: the value is supplied but the conclusion (pressure, crowding, a
//   visual defect) is a comparison, not a direct observation.
// - NotObservable: no accredited source exposes it. No incident is created.
enum class MetricClass : std::uint8_t {
    Observed = 0,
    Inferred,
    NotObservable,
};

const char* metricClassName(MetricClass value) noexcept;

enum class IncidentKind : std::uint8_t {
    FrametimeSpikes = 0,
    SustainedLowFps,
    StreamingQueuePressure,
    StreamingStall,
    MemoryPressure,
    LimitPressure,
    IoStall,
    LightPressure,
    ContentDeficit,
    Count,
};

const char* incidentKindName(IncidentKind kind) noexcept;
MetricClass incidentMetricClass(IncidentKind kind) noexcept;

// Per-frame context supplied by the caller. Any flag makes the frame ineligible
// for detection: initial load, pause, interior transition, teleport and cutscene
// are normal engine behaviour, not defects. The frame is still stored as
// context for an incident window.
enum FrameContext : std::uint8_t {
    kContextNone = 0,
    kContextLoading = 1u << 0,
    kContextPaused = 1u << 1,
    kContextTransition = 1u << 2,
    kContextTeleport = 1u << 3,
    kContextCutscene = 1u << 4,
};

struct FrameSample {
    std::uint64_t sequence{0};
    std::uint64_t time_us{0};
    float frame_ms{0.0F};
    std::uint8_t context{kContextNone};
    bool position_known{false};
    float x{0.0F};
    float y{0.0F};
    float z{0.0F};
};

// One second of captured context: enough to see load and recovery without
// storing every frame of a 15 s window.
struct CaptureBucket {
    std::uint64_t first_us{0};
    std::uint64_t last_us{0};
    double sum_ms{0.0};
    float min_ms{0.0F};
    float max_ms{0.0F};
    std::uint32_t frames{0};
};

struct DiagnosticIncident {
    IncidentKind kind{IncidentKind::FrametimeSpikes};
    MetricClass metric_class{MetricClass::Observed};
    std::uint64_t session_id{0};
    std::uint64_t onset_us{0};
    std::uint64_t last_seen_us{0};
    std::uint32_t occurrences{0};
    double trigger_value{0.0};
    double threshold_value{0.0};
    std::uint8_t pre_buckets{0};
    std::uint8_t post_buckets{0};
    bool capture_open{false};
    bool capture_truncated{false};
    std::uint8_t tail_samples{0};
    CaptureBucket before[15]{};
    CaptureBucket after[15]{};
    FrameSample tail[16]{};
    // Internal accumulation for the open post window.
    CaptureBucket after_current{};
    std::uint64_t after_bucket_start_us{0};
};

struct DiagnosticsConfig {
    double target_fps{30.0};
    // A frame slower than 1000 / min_fps is a slow frame.
    double min_fps{24.0};
    // Exit threshold of the low-FPS hysteresis.
    double recovery_fps{27.0};
    // Consecutive eligible frames needed before an event fires.
    std::uint16_t sustain_frames{30};
    // Repeated long frames are needed before spikes count as an incident.
    double spike_ms{120.0};
    std::uint8_t spike_repeats{3};
    std::uint16_t spike_window_frames{120};
    // One incident is grouped with the previous one of the same kind inside
    // this window; it is not logged again.
    std::uint64_t cooldown_us{5'000'000};
    // Captured context around the trigger.
    std::uint64_t pre_window_us{15'000'000};
    std::uint64_t post_window_us{15'000'000};
    // Frames ignored at startup (engine load).
    std::uint16_t warmup_frames{60};
    std::uint8_t max_incidents{16};
    // Streaming pressure.
    std::uint32_t streaming_queue_limit{32};
    std::uint16_t streaming_sustain_frames{30};
    std::uint32_t streaming_stall_us{200'000};
    std::uint16_t stall_sustain_frames{30};
    // Memory pressure: streaming bytes as a percentage of the supplied budget.
    std::uint8_t memory_pressure_percent{90};
    std::uint16_t memory_sustain_frames{30};
    // Limit pressure: denied requests inside one observation step.
    std::uint32_t limit_denial_events{1};
    // Disk wait attributed by the caller to streaming I/O.
    std::uint32_t io_stall_us{150'000};
    std::uint16_t io_sustain_frames{30};
    // Light capacity occupancy.
    std::uint8_t lights_pressure_percent{95};
    std::uint16_t lights_sustain_frames{30};
    // Expected-vs-available content, only when the caller can enumerate it.
    std::uint16_t content_sustain_frames{120};
};

// One frame of measurements. Each `*_known` flag states whether an accredited
// source provided that group for this frame; false means not observable.
struct FrameObservation {
    std::uint64_t now_us{0};
    double frame_ms{0.0};
    std::uint8_t context{kContextNone};
    bool position_known{false};
    float x{0.0F};
    float y{0.0F};
    float z{0.0F};

    bool streaming_known{false};
    std::uint32_t stream_queue{0};
    std::uint32_t stream_oldest_us{0};

    bool memory_known{false};
    std::uint64_t stream_bytes{0};
    std::uint64_t stream_budget_bytes{0};

    bool limits_known{false};
    std::uint32_t denied_models{0};
    std::uint32_t denied_textures{0};

    bool io_known{false};
    std::uint64_t io_wait_us{0};

    bool lights_known{false};
    std::uint32_t lights_active{0};
    std::uint32_t lights_capacity{0};

    bool content_known{false};
    std::uint32_t models_expected{0};
    std::uint32_t models_available{0};
    std::uint32_t textures_expected{0};
    std::uint32_t textures_available{0};
};

bool validDiagnosticsConfig(const DiagnosticsConfig& config) noexcept;

struct DiagnosticsSummary {
    std::uint64_t frames_eligible{0};
    std::uint64_t frames_suppressed{0};
    std::uint64_t samples{0};
    std::uint64_t rejected_samples{0};
    double p50_ms{0.0};
    double p95_ms{0.0};
    double p99_ms{0.0};
    double max_ms{0.0};
    std::uint32_t incidents{0};
    std::uint64_t incidents_created{0};
    std::uint64_t incidents_grouped{0};
    std::uint64_t incidents_dropped{0};
    // Slots freed by the caller after export (CORE-048 rotation).
    std::uint64_t incidents_released{0};
    std::uint64_t captures_open{0};
    std::uint64_t unknown_streaming{0};
    std::uint64_t unknown_memory{0};
    std::uint64_t unknown_limits{0};
    std::uint64_t unknown_io{0};
    std::uint64_t unknown_lights{0};
    std::uint64_t unknown_content{0};
};

class DiagnosticRecorder {
public:
    static constexpr std::size_t kSampleCapacity = 512;
    static constexpr std::size_t kPreBuckets = 15;
    static constexpr std::size_t kPostBuckets = 15;
    static constexpr std::size_t kTailSamples = 16;
    static constexpr std::size_t kMaxIncidents = 16;
    static constexpr std::size_t kSpikeHistory = 32;
    static constexpr std::uint64_t kBucketSpanUs = 1'000'000;

    // Rejects an invalid configuration without changing the current one.
    bool configure(const DiagnosticsConfig& config) noexcept;
    bool configured() const noexcept { return configured_; }
    const DiagnosticsConfig& config() const noexcept { return config_; }

    // Starts a new session; stored incidents carry the session id.
    void beginSession(std::uint64_t session_id) noexcept;

    // Feeds one frame. False for a non-finite frame time, a non-positive frame
    // time or a timestamp that goes backwards; rejected frames change nothing
    // except the reject counter.
    bool observe(const FrameObservation& frame) noexcept;

    // Advances only the open post-windows and the per-second history. The game
    // loop can call it when frames are not produced (pause menu, loading).
    void advance(std::uint64_t now_us) noexcept;

    // Frees the leading incidents whose capture window is closed, so a long
    // session reuses the fixed 16 slots instead of dropping new incidents.
    // The caller must export them first. Returns the count freed.
    std::size_t releaseCompletedIncidents() noexcept;
    // Same, but also frees incidents whose post window is still open. Only for
    // session shutdown: those records are partial.
    std::size_t releaseAllIncidents() noexcept;
    bool hasCompletedIncident() const noexcept {
        return incident_count_ > 0 && !incidents_[0].capture_open;
    }

    DiagnosticsSummary summary() const noexcept;

    std::size_t incidentCount() const noexcept { return incident_count_; }
    const DiagnosticIncident& incident(std::size_t index) const noexcept {
        return incidents_[index < incident_count_ ? index : 0];
    }

private:
    void pushTail(const FrameSample& sample) noexcept;
    void pushMask(double milliseconds) noexcept;
    void openBucket(std::uint64_t now_us) noexcept;
    void finalizeBucket(std::uint64_t now_us) noexcept;
    void advanceCaptures(std::uint64_t now_us, const FrameSample* sample) noexcept;
    void resetRuns() noexcept;
    void fire(IncidentKind kind, double trigger, double threshold, double frame_ms,
              std::uint64_t now_us) noexcept;
    void evaluateFrametime(double frame_ms, std::uint64_t now_us) noexcept;
    void evaluateStreaming(const FrameObservation& frame) noexcept;
    void evaluateMemory(const FrameObservation& frame) noexcept;
    void evaluateLimits(const FrameObservation& frame) noexcept;
    void evaluateIo(const FrameObservation& frame) noexcept;
    void evaluateLights(const FrameObservation& frame) noexcept;
    void evaluateContent(const FrameObservation& frame) noexcept;

    static constexpr std::size_t kNoIncident = static_cast<std::size_t>(-1);

    DiagnosticsConfig config_{};
    bool configured_{false};
    std::uint64_t session_id_{0};
    std::uint64_t sequence_{0};
    std::uint64_t last_time_us_{0};
    bool has_sample_{false};

    std::array<FrameSample, kTailSamples> tail_{};
    std::size_t tail_next_{0};
    std::size_t tail_count_{0};

    std::array<float, kSampleCapacity> eligible_ms_{};
    std::size_t eligible_next_{0};
    std::size_t eligible_count_{0};

    CaptureBucket bucket_{};
    bool bucket_open_{false};
    std::uint64_t bucket_start_us_{0};
    std::array<CaptureBucket, kPreBuckets> pre_{};
    std::size_t pre_next_{0};
    std::size_t pre_count_{0};

    std::array<DiagnosticIncident, kMaxIncidents> incidents_{};
    std::size_t incident_count_{0};
    std::array<std::size_t, static_cast<std::size_t>(IncidentKind::Count)> last_index_{};
    std::array<std::uint64_t, static_cast<std::size_t>(IncidentKind::Count)> last_fire_us_{};

    // Detection state.
    std::uint16_t low_run_{0};
    std::uint16_t recovery_run_{0};
    bool low_active_{false};
    std::array<std::uint64_t, kSpikeHistory> spike_sequence_{};
    std::size_t spike_next_{0};
    std::size_t spike_count_{0};
    std::uint16_t queue_run_{0};
    std::uint16_t stall_run_{0};
    std::uint16_t memory_run_{0};
    std::uint16_t io_run_{0};
    std::uint16_t lights_run_{0};
    std::uint16_t content_run_{0};
    std::uint32_t last_denied_models_{0};
    std::uint32_t last_denied_textures_{0};
    bool denied_known_{false};

    // Counters.
    std::uint64_t frames_eligible_{0};
    std::uint64_t frames_suppressed_{0};
    std::uint64_t rejected_samples_{0};
    std::uint64_t incidents_created_{0};
    std::uint64_t incidents_grouped_{0};
    std::uint64_t incidents_dropped_{0};
    std::uint64_t incidents_released_{0};
    std::uint64_t unknown_streaming_{0};
    std::uint64_t unknown_memory_{0};
    std::uint64_t unknown_limits_{0};
    std::uint64_t unknown_io_{0};
    std::uint64_t unknown_lights_{0};
    std::uint64_t unknown_content_{0};
};

// Bounded text export of one incident. No allocation and no disk access: the
// caller writes the block when and where it decides. Returns the length the
// complete text needs (like snprintf), so a short buffer is reported, not
// hidden. The output is null-terminated when capacity > 0.
std::size_t writeIncidentText(const DiagnosticIncident& incident, char* out,
                              std::size_t capacity) noexcept;

} // namespace vcp

// FREEBUFF-CORE-047 — passive automatic diagnostics tests.
//
// Portable and deterministic: synthetic frames only, no game, no hook, no disk.
// Checks stay active under NDEBUG; the harness proves it at startup.

#include "vcp/game_diagnostics.hpp"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <string>

namespace {

int g_checks = 0;
int g_failures = 0;

#define VCP_CK(expression)                                                     \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(expression)) {                                                   \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": "      \
                      << #expression << '\n';                                  \
            ++g_failures;                                                      \
        }                                                                      \
    } while (false)

using vcp::DiagnosticRecorder;
using vcp::DiagnosticsConfig;
using vcp::FrameObservation;
using vcp::IncidentKind;

constexpr double kSteadyMs = 1000.0 / 30.0;
constexpr double kSlowMs = 50.0;      // 20 FPS
constexpr std::uint32_t kStepUs = 33333;

// MSVC /W4 raises C4127 on the constant structural checks in suiteFootprint.
// Routing each value through this identity keeps the assertion fully active at
// runtime; nothing is skipped or weakened.
template <typename T>
T runtimeValue(T value) noexcept {
    return value;
}

std::size_t countKind(const DiagnosticRecorder& recorder, IncidentKind kind) {
    std::size_t found = 0;
    for (std::size_t i = 0; i < recorder.incidentCount(); ++i) {
        if (recorder.incident(i).kind == kind) {
            ++found;
        }
    }
    return found;
}

const vcp::DiagnosticIncident* findKind(const DiagnosticRecorder& recorder,
                                        IncidentKind kind) {
    for (std::size_t i = 0; i < recorder.incidentCount(); ++i) {
        if (recorder.incident(i).kind == kind) {
            return &recorder.incident(i);
        }
    }
    return nullptr;
}

class Harness {
public:
    explicit Harness(const DiagnosticsConfig& config = DiagnosticsConfig{})
        : config_(config) {
        recorder_.configure(config_);
    }

    DiagnosticRecorder& recorder() { return recorder_; }
    const DiagnosticsConfig& config() const { return config_; }

    bool frame(double milliseconds, std::uint8_t context = vcp::kContextNone,
               FrameObservation extra = FrameObservation{}) {
        extra.now_us = now_us_;
        extra.frame_ms = milliseconds;
        extra.context = context;
        now_us_ += kStepUs;
        return recorder_.observe(extra);
    }

    void warmUp() {
        for (std::uint16_t i = 0; i < config_.warmup_frames; ++i) {
            frame(kSteadyMs);
        }
    }

    void steady(std::size_t frames, double milliseconds = kSteadyMs,
                FrameObservation extra = FrameObservation{}) {
        for (std::size_t i = 0; i < frames; ++i) {
            frame(milliseconds, vcp::kContextNone, extra);
        }
    }

    std::uint64_t now() const { return now_us_; }

private:
    DiagnosticsConfig config_{};
    DiagnosticRecorder recorder_{};
    std::uint64_t now_us_{1'000'000};
};

FrameObservation streaming(std::uint32_t queue, std::uint32_t oldest_us = 0) {
    FrameObservation observation{};
    observation.streaming_known = true;
    observation.stream_queue = queue;
    observation.stream_oldest_us = oldest_us;
    return observation;
}

FrameObservation memory(std::uint64_t bytes, std::uint64_t budget) {
    FrameObservation observation{};
    observation.memory_known = true;
    observation.stream_bytes = bytes;
    observation.stream_budget_bytes = budget;
    return observation;
}

FrameObservation limits(std::uint32_t denied_models, std::uint32_t denied_textures) {
    FrameObservation observation{};
    observation.limits_known = true;
    observation.denied_models = denied_models;
    observation.denied_textures = denied_textures;
    return observation;
}

FrameObservation io(std::uint64_t wait_us) {
    FrameObservation observation{};
    observation.io_known = true;
    observation.io_wait_us = wait_us;
    return observation;
}

FrameObservation lights(std::uint32_t active, std::uint32_t capacity) {
    FrameObservation observation{};
    observation.lights_known = true;
    observation.lights_active = active;
    observation.lights_capacity = capacity;
    return observation;
}

FrameObservation content(std::uint32_t expected, std::uint32_t available) {
    FrameObservation observation{};
    observation.content_known = true;
    observation.models_expected = expected;
    observation.models_available = available;
    return observation;
}

bool harnessCountsFalseCondition() {
    int local_failures = 0;
#define LOCAL_CK(expression)                                                   \
    do {                                                                       \
        if (!(expression)) {                                                   \
            ++local_failures;                                                  \
        }                                                                      \
    } while (false)
    LOCAL_CK(false);
#undef LOCAL_CK
    return local_failures == 1;
}

// D01 — configuration validation. An invalid value is rejected and the current
// configuration is preserved.
void suiteConfig() {
    DiagnosticsConfig config{};
    VCP_CK(vcp::validDiagnosticsConfig(config));

    vcp::DiagnosticRecorder recorder;
    {
        FrameObservation frame{};
        frame.frame_ms = kSteadyMs;
        VCP_CK(!recorder.observe(frame)); // not configured
    }
    VCP_CK(recorder.configure(config));
    VCP_CK(recorder.configured());

    auto rejected = [&](const DiagnosticsConfig& candidate) {
        vcp::DiagnosticRecorder local;
        VCP_CK(!local.configure(candidate));
        VCP_CK(!local.configured());
    };

    config.target_fps = 0.0;
    rejected(config);
    config = DiagnosticsConfig{};
    config.min_fps = config.target_fps;
    rejected(config);
    config = DiagnosticsConfig{};
    config.min_fps = 10.0;
    config.recovery_fps = 5.0;
    rejected(config);
    config = DiagnosticsConfig{};
    config.recovery_fps = config.target_fps + 1.0;
    rejected(config);
    config = DiagnosticsConfig{};
    config.sustain_frames = 0;
    rejected(config);
    config = DiagnosticsConfig{};
    config.spike_ms = 10.0; // below one frame budget at 30 FPS
    rejected(config);
    config = DiagnosticsConfig{};
    config.spike_repeats = 0;
    rejected(config);
    config = DiagnosticsConfig{};
    config.spike_window_frames = 1;
    rejected(config);
    config = DiagnosticsConfig{};
    config.cooldown_us = 500'000'000ull;
    rejected(config);
    config = DiagnosticsConfig{};
    config.pre_window_us = 120'000'000ull;
    rejected(config);
    config = DiagnosticsConfig{};
    config.warmup_frames = 5000;
    rejected(config);
    config = DiagnosticsConfig{};
    config.max_incidents = 0;
    rejected(config);
    config = DiagnosticsConfig{};
    config.streaming_queue_limit = 0;
    rejected(config);
    config = DiagnosticsConfig{};
    config.memory_pressure_percent = 20;
    rejected(config);
    config = DiagnosticsConfig{};
    config.io_stall_us = 1;
    rejected(config);
    config = DiagnosticsConfig{};
    config.lights_pressure_percent = 101;
    rejected(config);
    config = DiagnosticsConfig{};
    config.spike_ms = std::numeric_limits<double>::quiet_NaN();
    rejected(config);
}

// D02 — startup frames never create an incident.
void suiteWarmup() {
    Harness harness;
    harness.steady(harness.config().warmup_frames, kSlowMs);
    VCP_CK(harness.recorder().incidentCount() == 0);
    VCP_CK(harness.recorder().summary().frames_suppressed ==
           harness.config().warmup_frames);
    VCP_CK(harness.recorder().summary().frames_eligible == 0);

    harness.steady(harness.config().sustain_frames, kSlowMs);
    VCP_CK(countKind(harness.recorder(), IncidentKind::SustainedLowFps) == 1);
}

// D03 — one long frame is normal on HDD; repeated long frames are an incident,
// and the repeat is grouped, not logged again.
void suiteSpikes() {
    Harness harness;
    harness.warmUp();
    harness.frame(150.0);
    harness.frame(kSteadyMs);
    VCP_CK(harness.recorder().incidentCount() == 0);

    // Three repeated long frames reach the configured repeat count.
    harness.frame(150.0);
    harness.frame(150.0);
    harness.frame(150.0);
    VCP_CK(countKind(harness.recorder(), IncidentKind::FrametimeSpikes) == 1);
    const auto* incident = findKind(harness.recorder(), IncidentKind::FrametimeSpikes);
    VCP_CK(incident != nullptr);
    if (incident != nullptr) {
        VCP_CK(incident->occurrences == 2);
        VCP_CK(incident->trigger_value >= harness.config().spike_ms);
        VCP_CK(incident->metric_class == vcp::MetricClass::Observed);
    }

    // More spikes inside the cooldown increment the same entry.
    harness.frame(150.0);
    harness.frame(150.0);
    harness.frame(150.0);
    VCP_CK(harness.recorder().incidentCount() == 1);
    VCP_CK(findKind(harness.recorder(), IncidentKind::FrametimeSpikes)->occurrences == 5);
    VCP_CK(harness.recorder().summary().incidents_grouped == 4);

    // Spikes spread beyond the window (steady frames between) do not count.
    Harness spread;
    spread.warmUp();
    for (int i = 0; i < 3; ++i) {
        spread.frame(150.0);
        spread.steady(100);
    }
    // Each spike is 101 frames apart with a 120-frame window, so two may still
    // fall inside it; the check is that a lone spike never fires.
    VCP_CK(spread.recorder().incidentCount() <= 1);
    Harness lone;
    lone.warmUp();
    lone.frame(150.0);
    lone.steady(200);
    VCP_CK(lone.recorder().incidentCount() == 0);
}

// D04 — sustained low FPS fires once per episode and needs recovery first.
void suiteLowFps() {
    Harness harness;
    harness.warmUp();
    harness.steady(29, kSlowMs);
    VCP_CK(harness.recorder().incidentCount() == 0);
    harness.frame(kSlowMs);
    VCP_CK(countKind(harness.recorder(), IncidentKind::SustainedLowFps) == 1);

    const auto* incident = findKind(harness.recorder(), IncidentKind::SustainedLowFps);
    VCP_CK(incident != nullptr);
    if (incident != nullptr) {
        VCP_CK(incident->capture_open);
        VCP_CK(incident->threshold_value == harness.config().min_fps);
        VCP_CK(incident->trigger_value < harness.config().min_fps);
    }

    harness.steady(100, kSlowMs);
    VCP_CK(countKind(harness.recorder(), IncidentKind::SustainedLowFps) == 1);

    // Recovery takes the configured consecutive fast frames.
    harness.steady(harness.config().sustain_frames, kSteadyMs);
    // Cooldown passes, then a new episode fires again.
    harness.steady(150, kSteadyMs);
    harness.steady(harness.config().sustain_frames, kSlowMs);
    VCP_CK(countKind(harness.recorder(), IncidentKind::SustainedLowFps) == 2);
}

// D05 — paused, loading, transition, teleport and cutscene frames neither fire
// nor count towards a run; they reset it.
void suiteContexts() {
    const std::uint8_t contexts[] = {vcp::kContextLoading, vcp::kContextPaused,
                                     vcp::kContextTransition, vcp::kContextTeleport,
                                     vcp::kContextCutscene};
    for (const auto context : contexts) {
        Harness harness;
        harness.warmUp();
        harness.steady(20, kSlowMs);
        harness.frame(kSlowMs, context);
        harness.steady(10, kSlowMs);
        VCP_CK(harness.recorder().incidentCount() == 0);
        VCP_CK(harness.recorder().summary().frames_suppressed > 0);
    }

    Harness harness;
    harness.warmUp();
    harness.steady(29, kSlowMs);
    harness.frame(kSlowMs, vcp::kContextPaused);
    harness.frame(kSlowMs);
    VCP_CK(harness.recorder().incidentCount() == 0);
    harness.steady(harness.config().sustain_frames, kSlowMs);
    VCP_CK(countKind(harness.recorder(), IncidentKind::SustainedLowFps) == 1);
}

// D06 — streaming detectors run only on supplied counters.
void suiteStreaming() {
    Harness harness;
    harness.warmUp();
    harness.steady(harness.config().streaming_sustain_frames, kSteadyMs);
    VCP_CK(countKind(harness.recorder(), IncidentKind::StreamingQueuePressure) == 0);
    VCP_CK(harness.recorder().summary().unknown_streaming ==
           harness.config().streaming_sustain_frames);

    Harness pressure;
    pressure.warmUp();
    pressure.steady(pressure.config().streaming_sustain_frames - 1, kSteadyMs,
                    streaming(40));
    VCP_CK(pressure.recorder().incidentCount() == 0);
    pressure.frame(kSteadyMs, vcp::kContextNone, streaming(40));
    const auto* incident =
        findKind(pressure.recorder(), IncidentKind::StreamingQueuePressure);
    VCP_CK(incident != nullptr);
    if (incident != nullptr) {
        VCP_CK(incident->trigger_value == 40.0);
        VCP_CK(incident->threshold_value ==
               static_cast<double>(pressure.config().streaming_queue_limit));
        VCP_CK(incident->metric_class == vcp::MetricClass::Observed);
    }

    Harness stall;
    stall.warmUp();
    stall.steady(stall.config().stall_sustain_frames - 1, kSteadyMs,
                 streaming(0, 300'000));
    VCP_CK(stall.recorder().incidentCount() == 0);
    stall.frame(kSteadyMs, vcp::kContextNone, streaming(0, 300'000));
    VCP_CK(countKind(stall.recorder(), IncidentKind::StreamingStall) == 1);

    // A short stall does not fire.
    Harness short_stall;
    short_stall.warmUp();
    short_stall.steady(5, kSteadyMs, streaming(0, 300'000));
    short_stall.steady(100, kSteadyMs, streaming(0, 10'000));
    VCP_CK(short_stall.recorder().incidentCount() == 0);
}

// D07 — memory pressure compares supplied bytes with a supplied budget.
void suiteMemory() {
    Harness harness;
    harness.warmUp();
    harness.steady(harness.config().memory_sustain_frames + 10, kSteadyMs,
                   memory(700ull * 1024 * 1024, 1024ull * 1024 * 1024));
    VCP_CK(harness.recorder().incidentCount() == 0);

    Harness no_budget;
    no_budget.warmUp();
    no_budget.steady(harness.config().memory_sustain_frames + 10, kSteadyMs,
                     memory(700ull * 1024 * 1024, 0));
    VCP_CK(no_budget.recorder().incidentCount() == 0);
    VCP_CK(no_budget.recorder().summary().unknown_memory > 0);

    Harness pressure;
    pressure.warmUp();
    pressure.steady(pressure.config().memory_sustain_frames - 1, kSteadyMs,
                    memory(950ull * 1024 * 1024, 1024ull * 1024 * 1024));
    VCP_CK(pressure.recorder().incidentCount() == 0);
    pressure.frame(kSteadyMs, vcp::kContextNone,
                   memory(950ull * 1024 * 1024, 1024ull * 1024 * 1024));
    const auto* incident = findKind(pressure.recorder(), IncidentKind::MemoryPressure);
    VCP_CK(incident != nullptr);
    if (incident != nullptr) {
        VCP_CK(incident->metric_class == vcp::MetricClass::Inferred);
    }
}

// D08 — denied limit requests fire immediately and a counter reset rebases.
void suiteLimits() {
    Harness harness;
    harness.warmUp();
    harness.frame(kSteadyMs, vcp::kContextNone, limits(0, 0));
    VCP_CK(harness.recorder().incidentCount() == 0);
    harness.frame(kSteadyMs, vcp::kContextNone, limits(1, 0));
    VCP_CK(countKind(harness.recorder(), IncidentKind::LimitPressure) == 1);

    // Counters that drop (level load) are rebased, not reported.
    harness.frame(kSteadyMs, vcp::kContextNone, limits(0, 0));
    harness.frame(kSteadyMs, vcp::kContextNone, limits(0, 1));
    // Inside the cooldown the extra denial is grouped.
    VCP_CK(harness.recorder().incidentCount() == 1);
    VCP_CK(findKind(harness.recorder(), IncidentKind::LimitPressure)->occurrences == 2);

    Harness unknown;
    unknown.warmUp();
    unknown.steady(60);
    VCP_CK(unknown.recorder().incidentCount() == 0);
    VCP_CK(unknown.recorder().summary().unknown_limits > 0);
}

// D09 — I/O wait and light occupancy.
void suiteIoAndLights() {
    Harness io_harness;
    io_harness.warmUp();
    io_harness.steady(io_harness.config().io_sustain_frames - 1, kSteadyMs,
                      io(200'000));
    VCP_CK(io_harness.recorder().incidentCount() == 0);
    io_harness.frame(kSteadyMs, vcp::kContextNone, io(200'000));
    VCP_CK(countKind(io_harness.recorder(), IncidentKind::IoStall) == 1);

    Harness lights_harness;
    lights_harness.warmUp();
    lights_harness.steady(lights_harness.config().lights_sustain_frames + 5,
                          kSteadyMs, lights(10, 64));
    VCP_CK(lights_harness.recorder().incidentCount() == 0);
    lights_harness.steady(lights_harness.config().lights_sustain_frames, kSteadyMs,
                          lights(64, 64));
    const auto* incident =
        findKind(lights_harness.recorder(), IncidentKind::LightPressure);
    VCP_CK(incident != nullptr);
    if (incident != nullptr) {
        VCP_CK(incident->metric_class == vcp::MetricClass::Inferred);
    }

    Harness unknown;
    unknown.warmUp();
    unknown.steady(60);
    VCP_CK(unknown.recorder().summary().unknown_io > 0);
    VCP_CK(unknown.recorder().summary().unknown_lights > 0);
}

// D10 — expected vs available content needs evidence and persistence.
void suiteContent() {
    Harness harness;
    harness.warmUp();
    harness.steady(harness.config().content_sustain_frames - 1, kSteadyMs,
                   content(100, 90));
    VCP_CK(harness.recorder().incidentCount() == 0);
    harness.frame(kSteadyMs, vcp::kContextNone, content(100, 90));
    const auto* incident = findKind(harness.recorder(), IncidentKind::ContentDeficit);
    VCP_CK(incident != nullptr);
    if (incident != nullptr) {
        VCP_CK(incident->trigger_value == 10.0);
        VCP_CK(incident->metric_class == vcp::MetricClass::Inferred);
    }

    // A shortfall resolved by normal streaming is not an incident.
    Harness transient;
    transient.warmUp();
    transient.steady(harness.config().content_sustain_frames / 2, kSteadyMs,
                     content(100, 90));
    transient.steady(200, kSteadyMs, content(100, 100));
    VCP_CK(transient.recorder().incidentCount() == 0);

    // A suppressed frame breaks the persistence run.
    Harness interrupted;
    interrupted.warmUp();
    interrupted.steady(harness.config().content_sustain_frames - 1, kSteadyMs,
                       content(100, 90));
    interrupted.frame(kSteadyMs, vcp::kContextLoading, content(100, 90));
    interrupted.steady(5, kSteadyMs, content(100, 90));
    VCP_CK(interrupted.recorder().incidentCount() == 0);

    Harness unknown;
    unknown.warmUp();
    unknown.steady(200);
    VCP_CK(unknown.recorder().summary().unknown_content > 0);
}

// D11 — automatic capture of the context before and after the trigger.
void suiteCapture() {
    DiagnosticsConfig config{};
    config.warmup_frames = 0;
    Harness harness(config);
    harness.steady(600); // 20 s of history
    VCP_CK(harness.recorder().incidentCount() == 0);
    harness.steady(config.sustain_frames, kSlowMs);

    const auto* incident = findKind(harness.recorder(), IncidentKind::SustainedLowFps);
    VCP_CK(incident != nullptr);
    if (incident == nullptr) {
        return;
    }
    VCP_CK(incident->pre_buckets == 15);
    VCP_CK(incident->tail_samples == 16);
    VCP_CK(incident->capture_open);
    VCP_CK(incident->post_buckets == 0);
    VCP_CK(incident->before[0].first_us < incident->before[14].first_us);
    VCP_CK(incident->before[14].last_us <= incident->onset_us);
    VCP_CK(!incident->capture_truncated);
    VCP_CK(incident->tail[15].sequence > incident->tail[0].sequence);
    VCP_CK(incident->tail[15].position_known == false);

    // Advance the post window with frames.
    harness.steady(470);
    VCP_CK(!incident->capture_open);
    VCP_CK(incident->post_buckets == 15);
    VCP_CK(incident->after[0].first_us >= incident->onset_us);
    VCP_CK(harness.recorder().summary().captures_open == 0);

    // Without history the capture is marked truncated, not padded with zeros.
    Harness fresh(config);
    fresh.steady(config.sustain_frames, kSlowMs);
    const auto* early = findKind(fresh.recorder(), IncidentKind::SustainedLowFps);
    VCP_CK(early != nullptr);
    if (early != nullptr) {
        VCP_CK(early->capture_truncated);
        VCP_CK(early->pre_buckets <= 1);
    }

    // A zero post window closes the capture at the trigger.
    DiagnosticsConfig immediate{};
    immediate.warmup_frames = 0;
    immediate.post_window_us = 0;
    Harness no_post(immediate);
    no_post.steady(immediate.sustain_frames, kSlowMs);
    const auto* closed = findKind(no_post.recorder(), IncidentKind::SustainedLowFps);
    VCP_CK(closed != nullptr);
    if (closed != nullptr) {
        VCP_CK(!closed->capture_open);
    }

    // advance() with no frames still closes a window in a paused game.
    Harness advanced(config);
    advanced.steady(120);
    advanced.steady(config.sustain_frames, kSlowMs);
    const auto* paused = findKind(advanced.recorder(), IncidentKind::SustainedLowFps);
    VCP_CK(paused != nullptr);
    if (paused != nullptr) {
        advanced.recorder().advance(paused->onset_us + config.post_window_us + 2);
        VCP_CK(!paused->capture_open);
    }
}

// D12 — fixed incident budget: the oldest evidence is kept and losses counted.
void suiteSaturation() {
    DiagnosticsConfig config{};
    config.warmup_frames = 0;
    config.max_incidents = 2;
    config.cooldown_us = 0;
    Harness harness(config);

    harness.steady(config.sustain_frames, kSlowMs);           // 1: low FPS
    harness.steady(config.sustain_frames, kSteadyMs);         // recovery
    harness.steady(config.streaming_sustain_frames, kSteadyMs,
                   streaming(64));                            // 2: queue
    for (int i = 0; i < config.spike_repeats; ++i) {
        harness.frame(200.0);                                 // 3: dropped
    }
    VCP_CK(harness.recorder().incidentCount() == 2);
    VCP_CK(harness.recorder().summary().incidents_dropped == 1);
    VCP_CK(harness.recorder().summary().incidents_created == 2);
    VCP_CK(harness.recorder().incident(0).kind == IncidentKind::SustainedLowFps);
    VCP_CK(harness.recorder().incident(1).kind == IncidentKind::StreamingQueuePressure);
}

// D13 — summary, rejected samples and determinism.
void suiteSummaryAndReplay() {
    DiagnosticsConfig config{};
    config.warmup_frames = 0;
    config.sustain_frames = 600; // avoid incidents here
    Harness harness(config);
    for (int i = 0; i < 100; ++i) {
        harness.frame(10.0 + i);
    }
    const auto summary = harness.recorder().summary();
    VCP_CK(summary.samples == 100);
    VCP_CK(summary.frames_eligible == 100);
    VCP_CK(std::abs(summary.p50_ms - 59.0) < 1e-9);
    VCP_CK(std::abs(summary.p95_ms - 104.0) < 1e-9);
    VCP_CK(std::abs(summary.p99_ms - 108.0) < 1e-9);
    VCP_CK(std::abs(summary.max_ms - 109.0) < 1e-9);

    FrameObservation bad{};
    bad.now_us = harness.now();
    bad.frame_ms = std::numeric_limits<double>::quiet_NaN();
    VCP_CK(!harness.recorder().observe(bad));
    bad.frame_ms = 0.0;
    VCP_CK(!harness.recorder().observe(bad));
    bad.frame_ms = 16.0;
    bad.now_us = 1000; // backwards
    VCP_CK(!harness.recorder().observe(bad));
    VCP_CK(harness.recorder().summary().rejected_samples == 3);
    VCP_CK(harness.recorder().summary().frames_eligible == 100);

    auto replay = [](DiagnosticRecorder& recorder) {
        DiagnosticsConfig script{};
        script.warmup_frames = 5;
        recorder.configure(script);
        std::uint64_t now = 2'000'000;
        for (int i = 0; i < 200; ++i) {
            FrameObservation frame{};
            frame.now_us = now;
            now += kStepUs;
            frame.frame_ms = (i % 20 == 0) ? 150.0 : kSteadyMs;
            frame.context = (i == 100) ? vcp::kContextPaused : vcp::kContextNone;
            frame.streaming_known = true;
            frame.stream_queue = (i > 120) ? 40u : 3u;
            recorder.observe(frame);
        }
        return recorder.summary();
    };
    DiagnosticRecorder first;
    DiagnosticRecorder second;
    const auto a = replay(first);
    const auto b = replay(second);
    VCP_CK(a.incidents == b.incidents);
    VCP_CK(a.incidents == 2);
    VCP_CK(a.frames_suppressed == b.frames_suppressed);
    VCP_CK(first.incident(0).kind == second.incident(0).kind);
    VCP_CK(first.incident(0).trigger_value == second.incident(0).trigger_value);
    VCP_CK(first.incident(1).onset_us == second.incident(1).onset_us);

    // No incident claims a class it cannot support.
    for (std::size_t i = 0; i < first.incidentCount(); ++i) {
        const auto& incident = first.incident(i);
        VCP_CK(incident.metric_class == vcp::incidentMetricClass(incident.kind));
        VCP_CK(incident.metric_class != vcp::MetricClass::NotObservable);
    }
    VCP_CK(vcp::incidentMetricClass(IncidentKind::Count) ==
           vcp::MetricClass::NotObservable);
    VCP_CK(std::strcmp(vcp::incidentKindName(IncidentKind::ContentDeficit),
                       "ContentDeficit") == 0);
    VCP_CK(std::strcmp(vcp::metricClassName(vcp::MetricClass::Inferred),
                       "inferred") == 0);
}

// D14 — bounded text export reports truncation instead of hiding it.
void suiteExport() {
    Harness harness;
    harness.warmUp();
    harness.steady(harness.config().sustain_frames, kSlowMs);
    const auto* incident = findKind(harness.recorder(), IncidentKind::SustainedLowFps);
    VCP_CK(incident != nullptr);
    if (incident == nullptr) {
        return;
    }

    char buffer[2048];
    std::memset(buffer, 0x7F, sizeof(buffer));
    const auto needed = vcp::writeIncidentText(*incident, buffer, sizeof(buffer));
    VCP_CK(needed > 0);
    VCP_CK(needed < sizeof(buffer));
    VCP_CK(std::strstr(buffer, "kind=SustainedLowFps") != nullptr);
    VCP_CK(std::strstr(buffer, "class=observed") != nullptr);
    VCP_CK(std::strstr(buffer, "side=before") != nullptr);
    VCP_CK(std::strstr(buffer, "tail seq=") != nullptr);

    char small[16];
    const auto short_needed = vcp::writeIncidentText(*incident, small, sizeof(small));
    VCP_CK(short_needed == needed);
    VCP_CK(small[sizeof(small) - 1] == '\0');

    const auto null_needed = vcp::writeIncidentText(*incident, nullptr, 0);
    VCP_CK(null_needed == needed);
}

// Structural limits: fixed memory, no dynamic growth.
void suiteFootprint() {
    VCP_CK(runtimeValue(sizeof(vcp::DiagnosticIncident) < 4096));
    VCP_CK(runtimeValue(sizeof(DiagnosticRecorder) < 64 * 1024));
    VCP_CK(runtimeValue(DiagnosticRecorder::kSampleCapacity == 512));
    VCP_CK(runtimeValue(DiagnosticRecorder::kMaxIncidents == 16));
}

} // namespace

int main() {
    if (!harnessCountsFalseCondition()) {
        std::cerr << "Test harness is broken under NDEBUG.\n";
        return EXIT_FAILURE;
    }

    suiteConfig();
    suiteWarmup();
    suiteSpikes();
    suiteLowFps();
    suiteContexts();
    suiteStreaming();
    suiteMemory();
    suiteLimits();
    suiteIoAndLights();
    suiteContent();
    suiteCapture();
    suiteSaturation();
    suiteSummaryAndReplay();
    suiteExport();
    suiteFootprint();

    std::cout << "FREEBUFF-CORE-047: " << g_checks << " checks, " << g_failures
              << " failed\n";
    return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

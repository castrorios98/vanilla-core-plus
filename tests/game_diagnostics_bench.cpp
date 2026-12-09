// FREEBUFF-CORE-047 — cost of the passive recorder on the host CPU.
//
// A/A: the same script twice. A/B: the recorder against a per-frame summary
// reference (a full sort and all comparisons every frame) that a naive logger
// would do. The numbers are host CPU time, not in-game FPS.

#include "vcp/game_diagnostics.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <vector>

namespace {

constexpr int kFrames = 20000;
constexpr int kRepeats = 5;

std::uint64_t nowNs() {
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                                          std::chrono::steady_clock::now().time_since_epoch())
                                          .count());
}

vcp::FrameObservation sample(std::uint64_t time_us) {
    vcp::FrameObservation frame{};
    frame.now_us = time_us;
    frame.frame_ms = 33.333;
    frame.context = vcp::kContextNone;
    frame.position_known = true;
    frame.x = 100.0F;
    frame.y = 200.0F;
    frame.z = 10.0F;
    frame.streaming_known = true;
    frame.stream_queue = 6;
    frame.stream_oldest_us = 20'000;
    frame.memory_known = true;
    frame.stream_bytes = 600ull * 1024 * 1024;
    frame.stream_budget_bytes = 1024ull * 1024 * 1024;
    frame.limits_known = true;
    frame.denied_models = 0;
    frame.denied_textures = 0;
    frame.io_known = true;
    frame.io_wait_us = 2'000;
    frame.lights_known = true;
    frame.lights_active = 12;
    frame.lights_capacity = 64;
    frame.content_known = true;
    frame.models_expected = 100;
    frame.models_available = 100;
    frame.textures_expected = 200;
    frame.textures_available = 200;
    return frame;
}

// Recorder pass. Returns the checksum so the compiler cannot drop the work.
std::uint64_t recorderPass(int frames, double& ns_per_frame) {
    vcp::DiagnosticsConfig config{};
    config.warmup_frames = 30;
    vcp::DiagnosticRecorder recorder;
    recorder.configure(config);
    std::uint64_t checksum = 0;
    std::uint64_t time_us = 1'000'000;
    const auto start = nowNs();
    for (int i = 0; i < frames; ++i) {
        auto frame = sample(time_us);
        time_us += 33333;
        if (i % 5000 == 0) {
            frame.stream_queue = 40; // short burst, still below the sustain count
        }
        recorder.observe(frame);
        if ((i & 1023) == 0) {
            checksum += recorder.incidentCount();
        }
    }
    const auto elapsed = nowNs() - start;
    ns_per_frame = static_cast<double>(elapsed) / frames;
    checksum += recorder.summary().samples;
    return checksum;
}

// Naive reference: full percentile summary every frame plus all threshold
// comparisons, which is the cost this design avoids.
std::uint64_t naivePass(int frames, double& ns_per_frame) {
    std::vector<double> samples(300, 33.333);
    std::size_t next = 0;
    std::uint64_t checksum = 0;
    const auto start = nowNs();
    for (int i = 0; i < frames; ++i) {
        samples[next] = (i % 5000 == 0) ? 45.0 : 33.333;
        next = (next + 1) % samples.size();
        auto sorted = samples;
        std::sort(sorted.begin(), sorted.end());
        const auto p50 = sorted[sorted.size() / 2];
        const auto p95 = sorted[static_cast<std::size_t>(0.95 * sorted.size())];
        const auto p99 = sorted[static_cast<std::size_t>(0.99 * sorted.size())];
        const auto maximum = sorted.back();
        checksum += static_cast<std::uint64_t>(p50 + p95 + p99 + maximum);
        checksum += (p95 > 41.667) ? 1u : 0u;
        checksum += (maximum > 120.0) ? 1u : 0u;
    }
    const auto elapsed = nowNs() - start;
    ns_per_frame = static_cast<double>(elapsed) / frames;
    return checksum;
}

double median(std::vector<double> values) {
    std::sort(values.begin(), values.end());
    return values[values.size() / 2];
}

} // namespace

int main() {
    std::vector<double> first;
    std::vector<double> second;
    std::uint64_t checksum = 0;
    for (int repeat = 0; repeat < kRepeats; ++repeat) {
        double a = 0.0;
        double b = 0.0;
        checksum += recorderPass(kFrames, a);
        checksum += recorderPass(kFrames, b);
        first.push_back(a);
        second.push_back(b);
    }
    const double a_median = median(first);
    const double b_median = median(second);

    std::vector<double> naive;
    for (int repeat = 0; repeat < kRepeats; ++repeat) {
        double value = 0.0;
        checksum += naivePass(kFrames / 8, value);
        naive.push_back(value);
    }
    const double naive_median = median(naive);

    std::printf("frames=%d repeats=%d checksum=%llu\n", kFrames, kRepeats,
                static_cast<unsigned long long>(checksum));
    std::printf("aa_first_ns_per_frame=%.2f aa_second_ns_per_frame=%.2f "
                "aa_delta_percent=%.2f\n",
                a_median, b_median, (b_median - a_median) / a_median * 100.0);
    std::printf("recorder_ns_per_frame=%.2f naive_ns_per_frame=%.2f ratio=%.2f\n",
                a_median, naive_median, naive_median / a_median);
    std::printf("sizeof_recorder_bytes=%zu sizeof_incident_bytes=%zu\n",
                sizeof(vcp::DiagnosticRecorder), sizeof(vcp::DiagnosticIncident));
    return 0;
}

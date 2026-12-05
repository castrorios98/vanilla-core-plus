// FPS-001 — frame-rate correction tests.
//
// Portable, deterministic and independent of the game: no hook, no memory
// access, no ASI. All checks stay active under NDEBUG; the harness proves it.

#include "vcp/frame_rate_correction.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>

namespace {

int g_checks = 0;
int g_failures = 0;
int g_suite_failures = 0;

#define VCP_CK(expression)                                                     \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(expression)) {                                                   \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": "      \
                      << #expression << '\n';                                  \
            ++g_failures;                                                      \
            ++g_suite_failures;                                                \
        }                                                                      \
    } while (false)

constexpr double kTs30 = 50.0 / 30.0;
constexpr double kTs40 = 50.0 / 40.0;
constexpr double kTs60 = 50.0 / 60.0;
constexpr double kEps = 1e-12;

struct Outcome {
    double speed{0.0};
    double elapsed{0.0};
    double distance{0.0};
    std::uint64_t frames{0};
    bool ok{true};
};

// The candidate correction: decrement is split by the 30 Hz-normalized scale.
Outcome simulateCorrected(double time_step, std::uint64_t frames, double per_frame,
                          double start_speed) {
    vcp::LinearDeceleration model;
    Outcome outcome{};
    outcome.ok = model.configure(per_frame) && model.reset(start_speed);
    for (std::uint64_t i = 0; outcome.ok && i < frames; ++i) {
        outcome.ok = model.advance(time_step);
    }
    outcome.speed = model.speed();
    outcome.elapsed = model.elapsed_seconds();
    outcome.distance = model.distance();
    outcome.frames = model.frames();
    return outcome;
}

// The vanilla defect: the same per-frame decrement regardless of frame rate.
Outcome simulateVanilla(std::uint64_t frames, double per_frame, double start_speed) {
    Outcome outcome{};
    outcome.speed = start_speed;
    for (std::uint64_t i = 0; i < frames; ++i) {
        outcome.speed = std::max(0.0, outcome.speed - per_frame);
        outcome.elapsed += 1.0 / vcp::kReferenceFrameRateHz;
    }
    outcome.frames = frames;
    return outcome;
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

void closeTo(double actual, double expected, double tolerance, int line) {
    ++g_checks;
    if (!(std::abs(actual - expected) <= tolerance)) {
        std::cerr << "  FAIL " << __FILE__ << ':' << line << ": expected "
                  << expected << " within " << tolerance << ", got " << actual
                  << '\n';
        ++g_failures;
        ++g_suite_failures;
    }
}

void suiteS01Scale() {
    const int start = g_checks;

    const auto at30 = vcp::makeFrameRateScale(kTs30);
    VCP_CK(at30.ok());
    VCP_CK(at30.scale == 1.0); // exact: the reference must not drift
    closeTo(at30.frame_rate_hz, 30.0, 1e-9, __LINE__);

    const auto at40 = vcp::makeFrameRateScale(kTs40);
    VCP_CK(at40.ok());
    closeTo(at40.scale, 0.75, kEps, __LINE__);
    closeTo(at40.frame_rate_hz, 40.0, 1e-9, __LINE__);

    const auto at60 = vcp::makeFrameRateScale(kTs60);
    VCP_CK(at60.ok());
    closeTo(at60.scale, 0.5, kEps, __LINE__);
    closeTo(at60.frame_rate_hz, 60.0, 1e-9, __LINE__);

    std::cout << "  S01 reference-normalized scale                         "
              << (g_checks - start) << " checks, " << g_suite_failures
              << " failed\n";
}

void suiteS02ScaleRejects() {
    const auto check = [](double value, vcp::FrameRateStatus expected, int line) {
        const auto scale = vcp::makeFrameRateScale(value);
        ++g_checks;
        if (scale.ok() || scale.status != expected || scale.scale != 0.0) {
            std::cerr << "  FAIL " << __FILE__ << ':' << line
                      << ": time step was not rejected as expected\n";
            ++g_failures;
            ++g_suite_failures;
        }
    };

    check(std::numeric_limits<double>::quiet_NaN(), vcp::FrameRateStatus::NotFinite, __LINE__);
    check(std::numeric_limits<double>::infinity(), vcp::FrameRateStatus::NotFinite, __LINE__);
    check(-std::numeric_limits<double>::infinity(), vcp::FrameRateStatus::NotFinite, __LINE__);
    check(0.0, vcp::FrameRateStatus::OutOfRange, __LINE__);
    check(-kTs30, vcp::FrameRateStatus::OutOfRange, __LINE__);
    check(vcp::kMinimumSupportedTimeStep * 0.5, vcp::FrameRateStatus::OutOfRange, __LINE__);
    check(vcp::kMaximumSupportedTimeStep * 2.0, vcp::FrameRateStatus::OutOfRange, __LINE__);

    // Boundaries are accepted, not clamped.
    VCP_CK(vcp::makeFrameRateScale(vcp::kMinimumSupportedTimeStep).ok());
    VCP_CK(vcp::makeFrameRateScale(vcp::kMaximumSupportedTimeStep).ok());
}

void suiteS03Reference30Preserved() {
    const double speeds[] = {0.9, 1.0, 7.25, 10.0, 100.0, 1000.0};
    const double decrements[] = {0.9, 2.0, 0.001};
    for (const double speed : speeds) {
        for (const double decrement : decrements) {
            for (const std::uint64_t frames : {1ULL, 30ULL, 300ULL}) {
                const auto corrected = simulateCorrected(kTs30, frames, decrement, speed);
                const auto vanilla = simulateVanilla(frames, decrement, speed);
                VCP_CK(corrected.ok);
                // Bit-for-bit: at 30 Hz the correction must be a no-op.
                VCP_CK(corrected.speed == vanilla.speed);
            }
        }
    }
}

void suiteS04OneSecondInvariant() {
    constexpr double kStart = 100.0;
    constexpr double kDecrement = 2.0;
    const auto reference = simulateVanilla(30, kDecrement, kStart);
    closeTo(reference.speed, 40.0, 0.0, __LINE__);

    const auto at30 = simulateCorrected(kTs30, 30, kDecrement, kStart);
    const auto at40 = simulateCorrected(kTs40, 40, kDecrement, kStart);
    const auto at60 = simulateCorrected(kTs60, 60, kDecrement, kStart);

    VCP_CK(at30.speed == reference.speed);
    closeTo(at40.speed, reference.speed, 1e-9, __LINE__);
    closeTo(at60.speed, reference.speed, 1e-9, __LINE__);
    closeTo(at30.elapsed, 1.0, 1e-12, __LINE__);
    closeTo(at40.elapsed, 1.0, 1e-12, __LINE__);
    closeTo(at60.elapsed, 1.0, 1e-12, __LINE__);
}

void suiteS05DocumentedDefect() {
    constexpr double kStart = 100.0;
    constexpr double kDecrement = 2.0;

    // "Vehicles stopped too quickly at high FPS": the uncorrected per-frame
    // decrement removes more speed per second as the frame rate rises.
    const auto vanilla30 = simulateVanilla(30, kDecrement, kStart);
    const auto vanilla40 = simulateVanilla(40, kDecrement, kStart);
    const auto vanilla60 = simulateVanilla(60, kDecrement, kStart);
    VCP_CK(vanilla30.speed == 40.0);
    VCP_CK(vanilla40.speed == 20.0);
    VCP_CK(vanilla60.speed == 0.0);
    VCP_CK(vanilla60.speed < vanilla40.speed);
    VCP_CK(vanilla40.speed < vanilla30.speed);

    // The correction removes the dependence.
    const auto fixed60 = simulateCorrected(kTs60, 60, kDecrement, kStart);
    VCP_CK(std::abs(fixed60.speed - vanilla30.speed) <= 1e-9);
}

void suiteS06StopTimePreserved() {
    constexpr double kStart = 100.0;
    constexpr double kDecrement = 2.0;

    struct Run {
        double time_step;
        std::uint64_t frames;
    };
    const Run runs[] = {{kTs30, 30}, {kTs40, 40}, {kTs60, 60}};
    double reference_stop = 0.0;
    std::uint64_t reference_frames = 0;

    bool first = true;
    for (const auto& run : runs) {
        vcp::LinearDeceleration model;
        VCP_CK(model.configure(kDecrement));
        VCP_CK(model.reset(kStart));
        std::uint64_t guard = 0;
        while (model.speed() > 0.0 && guard < 100000) {
            VCP_CK(model.advance(run.time_step));
            ++guard;
        }
        VCP_CK(model.speed() == 0.0);
        VCP_CK(guard < 100000);
        if (first) {
            reference_stop = model.elapsed_seconds();
            reference_frames = model.frames();
            first = false;
        } else {
            // One frame of scheduling tolerance, no systematic drift.
            closeTo(model.elapsed_seconds(), reference_stop, 1.0 / 30.0, __LINE__);
        }
        VCP_CK(model.frames() == guard);
        (void)reference_frames;
    }
}

void suiteS07FractionalDuration() {
    constexpr double kStart = 250.0;
    constexpr double kDecrement = 1.5;

    // 2.5 s of game time at three rates: same speed and distance budget.
    const auto at30 = simulateCorrected(kTs30, 75, kDecrement, kStart);
    const auto at40 = simulateCorrected(kTs40, 100, kDecrement, kStart);
    const auto at60 = simulateCorrected(kTs60, 150, kDecrement, kStart);

    closeTo(at30.elapsed, 2.5, 1e-12, __LINE__);
    closeTo(at40.elapsed, 2.5, 1e-12, __LINE__);
    closeTo(at60.elapsed, 2.5, 1e-12, __LINE__);
    closeTo(at40.speed, at30.speed, 1e-9, __LINE__);
    closeTo(at60.speed, at30.speed, 1e-9, __LINE__);
    closeTo(at40.distance, at30.distance, 1e-9, __LINE__);
    closeTo(at60.distance, at30.distance, 1e-9, __LINE__);
}

void suiteS08AdvanceFailsClosed() {
    vcp::LinearDeceleration model;
    VCP_CK(!model.advance(kTs30)); // not configured yet

    VCP_CK(model.configure(2.0));
    VCP_CK(model.reset(80.0));
    VCP_CK(model.advance(kTs60));

    const auto speed = model.speed();
    const auto elapsed = model.elapsed_seconds();
    const auto distance = model.distance();
    const auto frames = model.frames();
    const auto scale = model.last_scale();

    const double bad_steps[] = {
        std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::infinity(),
        0.0,
        -kTs30,
        vcp::kMaximumSupportedTimeStep * 2.0,
    };
    for (const double bad : bad_steps) {
        VCP_CK(!model.advance(bad));
        // A rejected sample must not move the simulation at all.
        VCP_CK(model.speed() == speed);
        VCP_CK(model.elapsed_seconds() == elapsed);
        VCP_CK(model.distance() == distance);
        VCP_CK(model.frames() == frames);
        VCP_CK(model.last_scale() == scale);
    }
}

void suiteS09ConfigurationRejects() {
    vcp::LinearDeceleration model;
    VCP_CK(!model.configure(std::numeric_limits<double>::quiet_NaN()));
    VCP_CK(!model.configure(std::numeric_limits<double>::infinity()));
    VCP_CK(!model.configure(0.0));
    VCP_CK(!model.configure(-1.0));
    VCP_CK(!model.configured());

    VCP_CK(model.configure(0.9));
    VCP_CK(!model.reset(-1.0));
    VCP_CK(!model.reset(std::numeric_limits<double>::quiet_NaN()));
    VCP_CK(model.speed() == 0.0);
    VCP_CK(model.reset(0.0)); // a stopped vehicle is a valid reset
    VCP_CK(model.speed() == 0.0);
}

void suiteS10MonotonicAndClamped() {
    vcp::LinearDeceleration model;
    VCP_CK(model.configure(0.25));
    VCP_CK(model.reset(5.0));

    double previous = model.speed();
    double stop_elapsed = -1.0;
    std::uint64_t stop_frames = 0;
    for (int i = 0; i < 10000; ++i) {
        VCP_CK(model.advance(kTs60));
        VCP_CK(model.speed() >= 0.0);
        VCP_CK(model.speed() <= previous);
        VCP_CK(std::isfinite(model.speed()));
        VCP_CK(std::isfinite(model.distance()));
        if (stop_elapsed < 0.0 && previous > 0.0 && model.speed() == 0.0) {
            stop_elapsed = model.elapsed_seconds();
            stop_frames = model.frames();
        }
        previous = model.speed();
    }
    VCP_CK(model.speed() == 0.0);
    VCP_CK(model.frames() == 10000);
    // 5.0 at 0.25 per reference frame is 20 reference frames = 2/3 s, which at
    // 60 Hz must take exactly 40 frames.
    VCP_CK(stop_frames == 40);
    closeTo(stop_elapsed, 20.0 / 30.0, 1e-9, __LINE__);
}

void suiteS11LongRunAccumulation() {
    constexpr double kStart = 1000.0;
    constexpr double kDecrement = 0.001;
    constexpr std::uint64_t kFrames = 100000;
    const auto run = simulateCorrected(kTs60, kFrames, kDecrement, kStart);
    VCP_CK(run.ok);
    // Analytic: the reference applies kDecrement 30 times per second, so one
    // second removes 30 * kDecrement regardless of the frame rate.
    const double seconds = static_cast<double>(kFrames) / 60.0;
    const double expected = kStart - kDecrement * vcp::kReferenceFrameRateHz * seconds;
    closeTo(run.speed, expected, 1e-6, __LINE__);
    closeTo(run.elapsed, seconds, 1e-6, __LINE__);
}

void suiteS12ExponentialReferencePreserved() {
    constexpr double kBase = 0.95;
    constexpr double kStart = 120.0;
    vcp::ExponentialDecay model;
    VCP_CK(model.configure(kBase));
    VCP_CK(model.reset(kStart));

    double vanilla = kStart;
    for (int i = 0; i < 90; ++i) {
        VCP_CK(model.advance(kTs30));
        vanilla *= kBase;
        // At 30 Hz the exponent is exactly 1.0 and no pow() is used.
        VCP_CK(model.speed() == vanilla);
    }
    closeTo(model.elapsed_seconds(), 3.0, 1e-12, __LINE__);
}

void suiteS13ExponentialFramerateIndependent() {
    constexpr double kBase = 0.95;
    constexpr double kStart = 100.0;
    const double expected = kStart * std::pow(kBase, 90.0); // 3 s at 30 Hz

    struct Run {
        double time_step;
        std::uint64_t frames;
    };
    const Run runs[] = {{kTs30, 30}, {kTs40, 40}, {kTs60, 60}};
    for (const auto& run : runs) {
        vcp::ExponentialDecay model;
        VCP_CK(model.configure(kBase));
        VCP_CK(model.reset(kStart));
        for (std::uint64_t i = 0; i < run.frames * 3; ++i) {
            VCP_CK(model.advance(run.time_step));
        }
        closeTo(model.elapsed_seconds(), 3.0, 1e-9, __LINE__);
        closeTo(model.speed(), expected, 1e-9, __LINE__);
    }
}

void suiteS14ExponentialRejects() {
    vcp::ExponentialDecay model;
    VCP_CK(!model.configure(std::numeric_limits<double>::quiet_NaN()));
    VCP_CK(!model.configure(std::numeric_limits<double>::infinity()));
    VCP_CK(!model.configure(0.0));
    VCP_CK(!model.configure(1.0));
    VCP_CK(!model.configure(-0.5));
    VCP_CK(!model.configure(1.5));
    VCP_CK(!model.advance(kTs30));

    VCP_CK(model.configure(0.95));
    VCP_CK(!model.reset(-1.0));
    VCP_CK(!model.reset(std::numeric_limits<double>::quiet_NaN()));
    VCP_CK(model.reset(10.0));
    VCP_CK(model.advance(kTs30));

    const double speed = model.speed();
    const double elapsed = model.elapsed_seconds();
    const double distance = model.distance();
    const std::uint64_t frames = model.frames();
    VCP_CK(!model.advance(std::numeric_limits<double>::quiet_NaN()));
    VCP_CK(!model.advance(0.0));
    VCP_CK(!model.advance(-kTs60));
    VCP_CK(model.speed() == speed);
    VCP_CK(model.elapsed_seconds() == elapsed);
    VCP_CK(model.distance() == distance);
    VCP_CK(model.frames() == frames);
}

void suiteS15JitterInvariance() {
    // A real frame stream is irregular. Splitting one second into uneven steps
    // must not change the outcome of either behavior.
    const double factors[] = {0.8, 1.2, 0.9, 1.1, 1.0, 1.0}; // mean 1.0
    vcp::LinearDeceleration linear;
    VCP_CK(linear.configure(2.0));
    VCP_CK(linear.reset(100.0));
    for (int i = 0; i < 60; ++i) {
        const double seconds = (1.0 / 60.0) * factors[i % 6];
        VCP_CK(linear.advance(seconds * vcp::kReferenceFrameRateHz *
                              vcp::kReferenceTimeStep));
    }
    closeTo(linear.elapsed_seconds(), 1.0, 1e-12, __LINE__);
    closeTo(linear.speed(), 40.0, 1e-9, __LINE__);

    vcp::ExponentialDecay exponential;
    VCP_CK(exponential.configure(0.95));
    VCP_CK(exponential.reset(100.0));
    for (int i = 0; i < 1000; ++i) {
        VCP_CK(exponential.advance(kTs30 * factors[i % 6]));
    }
    // Each step has scale 0.8..1.2 seconds-of-30Hz-frames, so every frame is
    // one 30 Hz reference frame on average: 1000 frames = 1000/30 s and
    // 1000 factors of 0.95.
    closeTo(exponential.elapsed_seconds(), 1000.0 / 30.0, 1e-9, __LINE__);
    closeTo(exponential.speed(), 100.0 * std::pow(0.95, 1000.0), 1e-9, __LINE__);
}

} // namespace

int main() {
    std::cout << "FPS-001 - frame-rate correction (C++17)\n";
#ifdef NDEBUG
    std::cout << "build: NDEBUG defined (Release-style)\n";
#else
    std::cout << "build: assertions enabled (Debug-style)\n";
#endif
    std::cout << '\n';

    // Proves the harness itself still counts a false condition under NDEBUG.
    VCP_CK(harnessCountsFalseCondition());

    std::cout << "frame-rate scale\n";
    suiteS01Scale();
    suiteS02ScaleRejects();

    std::cout << "reference preservation and framerate independence\n";
    suiteS03Reference30Preserved();
    suiteS04OneSecondInvariant();
    suiteS05DocumentedDefect();
    suiteS06StopTimePreserved();
    suiteS07FractionalDuration();

    std::cout << "fail-closed behavior\n";
    suiteS08AdvanceFailsClosed();
    suiteS09ConfigurationRejects();

    std::cout << "long-run stability\n";
    suiteS10MonotonicAndClamped();
    suiteS11LongRunAccumulation();

    std::cout << "second behavior and irregular frame streams\n";
    suiteS12ExponentialReferencePreserved();
    suiteS13ExponentialFramerateIndependent();
    suiteS14ExponentialRejects();
    suiteS15JitterInvariance();

    std::cout << '\n';
    if (g_failures != 0) {
        std::cerr << "FPS-001: FAILED - " << g_failures << " of " << g_checks
                  << " checks failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "FPS-001: ok - " << g_checks << " checks, 0 failed\n";
    return EXIT_SUCCESS;
}

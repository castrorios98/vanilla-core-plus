// FIX-001 — SilentPatch game-timer accuracy tests.
//
// Portable and deterministic: no hook, no game memory, no ASI. All checks stay
// active under NDEBUG; the harness proves it at startup.

#include "vcp/game_timer.hpp"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>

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

// The vanilla behavior: a whole-millisecond counter that truncates each frame.
std::uint32_t vanillaCounter(double frame_ms, std::uint64_t frames) {
    std::uint32_t total = 0;
    for (std::uint64_t i = 0; i < frames; ++i) {
        total += static_cast<std::uint32_t>(frame_ms);
    }
    return total;
}

void suiteT01DocumentedDefect() {
    constexpr double kFrameMs = 0.4; // 2500 FPS
    constexpr std::uint64_t kFrames = 2500;

    // Negative: the documented defect is reproducible, the counter freezes.
    VCP_CK(vanillaCounter(kFrameMs, kFrames) == 0);

    // Positive: the corrected clock advances by one second.
    vcp::GameClock clock;
    for (std::uint64_t i = 0; i < kFrames; ++i) {
        VCP_CK(clock.advance(kFrameMs) == vcp::GameClockStatus::Ok);
    }
    closeTo(clock.total_ms(), 1000.0, 1e-9, __LINE__);
    VCP_CK(clock.frames() == kFrames);
}

void suiteT02ReferenceFrameRates() {
    const double rates[] = {30.0, 40.0, 60.0, 120.0, 1000.0, 2000.0, 2500.0};
    for (const double rate : rates) {
        vcp::GameClock clock;
        const auto frames = static_cast<std::uint64_t>(rate);
        const double frame_ms = 1000.0 / rate;
        for (std::uint64_t i = 0; i < frames; ++i) {
            VCP_CK(clock.advance(frame_ms) == vcp::GameClockStatus::Ok);
        }
        // One second of game time at every frame rate.
        closeTo(clock.total_ms(), 1000.0, 1e-6, __LINE__);
        VCP_CK(clock.whole_ms() <= 1000);
    }
}

void suiteT03SubMillisecondPreserved() {
    vcp::GameClock quarter;
    for (int i = 0; i < 2000; ++i) {
        VCP_CK(quarter.advance(0.25) == vcp::GameClockStatus::Ok);
    }
    closeTo(quarter.total_ms(), 500.0, 1e-9, __LINE__);
    VCP_CK(quarter.whole_ms() == 500);

    vcp::GameClock tiny;
    for (int i = 0; i < 1000000; ++i) {
        VCP_CK(tiny.advance(0.001) == vcp::GameClockStatus::Ok);
    }
    closeTo(tiny.total_ms(), 1000.0, 1e-6, __LINE__);
}

void suiteT04AboveThousandFps() {
    // 4 s at 2500 FPS: the case the documented fix targets.
    vcp::GameClock clock;
    for (int i = 0; i < 10000; ++i) {
        VCP_CK(clock.advance(0.4) == vcp::GameClockStatus::Ok);
    }
    closeTo(clock.total_ms(), 4000.0, 1e-6, __LINE__);
    VCP_CK(!clock.saturated());

    std::uint64_t periods = 0;
    VCP_CK(clock.completedPeriods(1000.0, periods));
    VCP_CK(periods == 4);
}

void suiteT05RejectsWithoutMutation() {
    vcp::GameClock clock;
    VCP_CK(clock.advance(16.0) == vcp::GameClockStatus::Ok);
    const auto whole = clock.whole_ms();
    const auto total = clock.total_ms();
    const auto frames = clock.frames();

    VCP_CK(clock.advance(std::numeric_limits<double>::quiet_NaN()) ==
           vcp::GameClockStatus::NotFinite);
    VCP_CK(clock.advance(std::numeric_limits<double>::infinity()) ==
           vcp::GameClockStatus::NotFinite);
    VCP_CK(clock.advance(-std::numeric_limits<double>::infinity()) ==
           vcp::GameClockStatus::NotFinite);
    VCP_CK(clock.advance(-0.001) == vcp::GameClockStatus::Negative);

    VCP_CK(clock.whole_ms() == whole);
    VCP_CK(clock.total_ms() == total);
    VCP_CK(clock.frames() == frames);

    // A zero delta is a valid frame, not an error.
    VCP_CK(clock.advance(0.0) == vcp::GameClockStatus::Ok);
    VCP_CK(clock.frames() == frames + 1);
}

void suiteT06SaturationNeverRewinds() {
    vcp::GameClock clock;
    VCP_CK(clock.advance(1.0e18) == vcp::GameClockStatus::Saturated);
    VCP_CK(clock.saturated());
    VCP_CK(clock.whole_ms() == vcp::kGameClockMaxWholeMs);
    closeTo(clock.total_ms(), static_cast<double>(vcp::kGameClockMaxWholeMs), 0.0,
            __LINE__);

    const auto saturated_total = clock.total_ms();
    VCP_CK(clock.advance(1.0) == vcp::GameClockStatus::Saturated);
    VCP_CK(clock.total_ms() == saturated_total);
    VCP_CK(clock.total_ms() >= saturated_total);
}

void suiteT07Reset() {
    vcp::GameClock clock;
    VCP_CK(clock.advance(33.3) == vcp::GameClockStatus::Ok);
    clock.reset();
    VCP_CK(clock.whole_ms() == 0);
    VCP_CK(clock.total_ms() == 0.0);
    VCP_CK(clock.frames() == 0);
    VCP_CK(!clock.saturated());
}

void suiteT08CompletedPeriods() {
    vcp::GameClock clock;
    for (int i = 0; i < 2500; ++i) {
        VCP_CK(clock.advance(0.4) == vcp::GameClockStatus::Ok);
    }

    std::uint64_t periods = 12345;
    VCP_CK(clock.completedPeriods(100.0, periods));
    VCP_CK(periods == 10);
    VCP_CK(clock.completedPeriods(1000.0, periods));
    VCP_CK(periods == 1);

    // Negative: invalid periods are rejected and the output is untouched.
    periods = 777;
    VCP_CK(!clock.completedPeriods(0.0, periods));
    VCP_CK(!clock.completedPeriods(-100.0, periods));
    VCP_CK(!clock.completedPeriods(std::numeric_limits<double>::quiet_NaN(), periods));
    VCP_CK(!clock.completedPeriods(std::numeric_limits<double>::infinity(), periods));
    VCP_CK(periods == 777);
}

void suiteT09PeriodIndependence() {
    const double rates[] = {30.0, 60.0, 2500.0};
    for (const double rate : rates) {
        vcp::GameClock clock;
        const auto frames = static_cast<std::uint64_t>(rate);
        for (std::uint64_t i = 0; i < frames; ++i) {
            VCP_CK(clock.advance(1000.0 / rate) == vcp::GameClockStatus::Ok);
        }
        std::uint64_t periods = 0;
        VCP_CK(clock.completedPeriods(100.0, periods));
        VCP_CK(periods == 10);
    }
}

void suiteT10MixedSamplesMonotonic() {
    vcp::GameClock clock;
    double previous = 0.0;
    std::uint64_t rejected = 0;
    for (int i = 0; i < 5000; ++i) {
        if (i % 97 == 0) {
            VCP_CK(clock.advance(-1.0) == vcp::GameClockStatus::Negative);
            ++rejected;
        } else {
            VCP_CK(clock.advance(0.4) == vcp::GameClockStatus::Ok);
        }
        VCP_CK(clock.total_ms() >= previous);
        previous = clock.total_ms();
    }
    VCP_CK(rejected == 52);
    closeTo(clock.total_ms(), 4948.0 * 0.4, 1e-9, __LINE__);
}

} // namespace

int main() {
    std::cout << "FIX-001 - game timer accuracy (C++17)\n";
#ifdef NDEBUG
    std::cout << "build: NDEBUG defined (Release-style)\n";
#else
    std::cout << "build: assertions enabled (Debug-style)\n";
#endif
    std::cout << '\n';

    VCP_CK(harnessCountsFalseCondition());

    std::cout << "documented defect and correction\n";
    suiteT01DocumentedDefect();
    suiteT02ReferenceFrameRates();
    suiteT03SubMillisecondPreserved();
    suiteT04AboveThousandFps();

    std::cout << "negative and boundary behavior\n";
    suiteT05RejectsWithoutMutation();
    suiteT06SaturationNeverRewinds();
    suiteT07Reset();
    suiteT08CompletedPeriods();

    std::cout << "frame-rate independence\n";
    suiteT09PeriodIndependence();
    suiteT10MixedSamplesMonotonic();

    std::cout << '\n';
    if (g_failures != 0) {
        std::cerr << "FIX-001: FAILED - " << g_failures << " of " << g_checks
                  << " checks failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "FIX-001: ok - " << g_checks << " checks, 0 failed\n";
    return EXIT_SUCCESS;
}

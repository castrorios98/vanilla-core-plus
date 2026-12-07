// VIGIL-001 — precise frame pacer tests (pure, no runtime wait).

#include "vcp/config.hpp"
#include "vcp/frame_pacing.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>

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

bool closeTo(double actual, double expected, double epsilon) {
    return std::fabs(actual - expected) <= epsilon;
}

void suiteV01Configuration() {
    vcp::FramePacer pacer;
    VCP_CK(!pacer.configure(vcp::FramePacingConfig{0.0, 1.5, 12.0}));
    VCP_CK(!pacer.configure(vcp::FramePacingConfig{-30.0, 1.5, 12.0}));
    VCP_CK(!pacer.configure(vcp::FramePacingConfig{1001.0, 1.5, 12.0}));
    VCP_CK(!pacer.configure(vcp::FramePacingConfig{
        std::numeric_limits<double>::quiet_NaN(), 1.5, 12.0}));
    VCP_CK(!pacer.configure(vcp::FramePacingConfig{30.0, -0.1, 12.0}));
    VCP_CK(!pacer.configure(vcp::FramePacingConfig{30.0, 5.1, 12.0}));
    VCP_CK(!pacer.configure(vcp::FramePacingConfig{30.0, 1.5, -1.0}));
    VCP_CK(!pacer.configure(vcp::FramePacingConfig{30.0, 1.5, 20.1}));
    VCP_CK(pacer.rejected() == 8);
    VCP_CK(!pacer.configured());

    // Unconfigured planners never ask for a wait.
    const auto plan = pacer.plan(0.0);
    VCP_CK(!plan.ok() && plan.status == vcp::PacingStatus::NotConfigured);
    VCP_CK(!plan.wait && plan.sleep_ms == 0.0 && plan.spin_ms == 0.0);

    VCP_CK(pacer.configure(vcp::FramePacingConfig{}));
    VCP_CK(pacer.configured());
    VCP_CK(closeTo(pacer.budgetMs(), 1000.0 / 30.0, 1e-12));
}

void suiteV02PlanAtThirty() {
    vcp::FramePacer pacer;
    VCP_CK(pacer.configure(vcp::FramePacingConfig{30.0, 1.5, 12.0}));

    const auto plan = pacer.plan(20.0);
    VCP_CK(plan.ok());
    VCP_CK(plan.wait);
    VCP_CK(closeTo(plan.budget_ms, 33.333333333333336, 1e-9));
    VCP_CK(closeTo(plan.remaining_ms, 13.333333333333336, 1e-9));
    VCP_CK(plan.correction_ms == 0.0);
    VCP_CK(closeTo(plan.spin_ms, 1.5, 1e-12));
    VCP_CK(closeTo(plan.sleep_ms, 11.833333333333336, 1e-9));
    VCP_CK(closeTo(plan.sleep_ms + plan.spin_ms, plan.remaining_ms, 1e-12));

    // Budget reached or exceeded: no negative wait.
    VCP_CK(pacer.plan(33.333333333333336).status == vcp::PacingStatus::BehindBudget);
    VCP_CK(pacer.plan(100.0).status == vcp::PacingStatus::BehindBudget);
    VCP_CK(pacer.plan(std::numeric_limits<double>::quiet_NaN()).status ==
           vcp::PacingStatus::NotFinite);
    VCP_CK(pacer.plan(std::numeric_limits<double>::infinity()).status ==
           vcp::PacingStatus::NotFinite);
}

void suiteV03OvershootLearning() {
    vcp::FramePacer pacer;
    VCP_CK(pacer.configure(vcp::FramePacingConfig{30.0, 1.5, 12.0}));
    VCP_CK(pacer.reportSleep(11.8, 15.8)); // 4 ms overshoot
    VCP_CK(pacer.sleeps() == 1);
    VCP_CK(closeTo(pacer.correctionMs(), 2.0, 1e-12));

    // The next plan subtracts the learned overshoot from the sleep.
    const auto plan = pacer.plan(20.0);
    VCP_CK(plan.ok());
    VCP_CK(closeTo(plan.correction_ms, 2.0, 1e-12));
    VCP_CK(closeTo(plan.sleep_ms, 9.833333333333336, 1e-9));

    // Negative overshoot is not a reward: the estimate decays and the
    // correction is never negative.
    VCP_CK(pacer.reportSleep(20.0, 10.0));
    VCP_CK(closeTo(pacer.correctionMs(), 1.0, 1e-12));

    // Invalid reports are rejected and change nothing.
    VCP_CK(!pacer.reportSleep(-1.0, 5.0));
    VCP_CK(!pacer.reportSleep(5.0, std::numeric_limits<double>::quiet_NaN()));
    VCP_CK(pacer.rejected() == 2);
    VCP_CK(pacer.totalSleepMs() > 0.0);
}

void suiteV04CorrectionBounds() {
    vcp::FramePacer pacer;
    VCP_CK(pacer.configure(vcp::FramePacingConfig{30.0, 1.5, 3.0}));
    for (int i = 0; i < 20; ++i) {
        VCP_CK(pacer.reportSleep(1.0, 21.0));
    }
    // The average saturates at the configured maximum, not at the raw overshoot.
    VCP_CK(closeTo(pacer.correctionMs(), 3.0, 1e-9));

    // The correction never exceeds the remaining budget.
    const auto plan = pacer.plan(32.0); // remaining ≈ 1.3333
    VCP_CK(plan.ok());
    VCP_CK(closeTo(plan.correction_ms, plan.remaining_ms, 1e-12));
    VCP_CK(plan.sleep_ms == 0.0);
    VCP_CK(plan.spin_ms == 0.0);
    VCP_CK(!plan.wait);
}

void suiteV05DeterminismAndSixty() {
    vcp::FramePacer first;
    vcp::FramePacer second;
    const vcp::FramePacingConfig config{60.0, 1.0, 10.0};
    VCP_CK(first.configure(config));
    VCP_CK(second.configure(config));

    VCP_CK(first.reportSleep(4.0, 6.0));
    VCP_CK(second.reportSleep(4.0, 6.0));

    for (int i = 0; i < 5; ++i) {
        const auto a = first.plan(10.0);
        const auto b = second.plan(10.0);
        VCP_CK(a.status == b.status);
        VCP_CK(closeTo(a.sleep_ms, b.sleep_ms, 1e-12));
        VCP_CK(closeTo(a.spin_ms, b.spin_ms, 1e-12));
    }

    // 60 Hz: 16.6667 ms of budget, 10 ms elapsed, 1 ms of learned overshoot.
    const auto plan = first.plan(10.0);
    VCP_CK(closeTo(plan.remaining_ms, 1000.0 / 60.0 - 10.0, 1e-9));
    VCP_CK(closeTo(plan.correction_ms, 1.0, 1e-12));
    VCP_CK(closeTo(plan.spin_ms, 1.0, 1e-12));
    VCP_CK(closeTo(plan.sleep_ms, plan.remaining_ms - 2.0, 1e-9));
    VCP_CK(first.frames() == 6); // five loop plans plus the one above
}

void suiteV06ConfigurationIntegration() {
    const auto parsed = vcp::parseConfig(
        "[Core]\nSchemaVersion=1\n[FrameRate]\nPacingSpinMillis=2.0\n"
        "PacingCorrectionMillis=8.0\n");
    VCP_CK(static_cast<bool>(parsed));
    VCP_CK(closeTo(parsed.config.frame_rate.pacing_spin_ms, 2.0, 1e-12));
    VCP_CK(closeTo(parsed.config.frame_rate.pacing_correction_ms, 8.0, 1e-12));

    vcp::FramePacer pacer;
    VCP_CK(pacer.configure(vcp::FramePacingConfig{
        parsed.config.frame_rate.reference_fps,
        parsed.config.frame_rate.pacing_spin_ms,
        parsed.config.frame_rate.pacing_correction_ms}));

    VCP_CK(vcp::parseConfig("[Core]\nSchemaVersion=1\n[FrameRate]\n"
                             "PacingSpinMillis=6\n")
               .error == vcp::ConfigError::InvalidValue);
    VCP_CK(vcp::parseConfig("[Core]\nSchemaVersion=1\n[FrameRate]\n"
                             "PacingCorrectionMillis=21\n")
               .error == vcp::ConfigError::InvalidValue);
    VCP_CK(vcp::parseConfig("[Core]\nSchemaVersion=1\n[FrameRate]\n"
                             "PacingSpinMillis=1\nPacingSpinMillis=1\n")
               .error == vcp::ConfigError::DuplicateKey);
}

void suiteV07RejectsClockRegression() {
    for (const double fps : {30.0, 40.0, 60.0}) {
        vcp::FramePacer pacer;
        VCP_CK(pacer.configure(vcp::FramePacingConfig{fps, 1.0, 10.0}));
        const auto rejected = pacer.plan(-1.0);
        VCP_CK(rejected.status == vcp::PacingStatus::NegativeElapsed);
        VCP_CK(!rejected.wait);
        VCP_CK(rejected.sleep_ms == 0.0);
        VCP_CK(rejected.spin_ms == 0.0);
        VCP_CK(pacer.frames() == 0);
        const auto plan = pacer.plan(0.25);
        VCP_CK(plan.ok());
        VCP_CK(closeTo(plan.remaining_ms, 1000.0 / fps - 0.25, 1e-12));
        VCP_CK(plan.sleep_ms + plan.spin_ms <= plan.budget_ms);
    }
}

} // namespace

int main() {
    std::cout << "VIGIL-001 - precise frame pacing (C++17)\n\n";
    suiteV01Configuration();
    suiteV02PlanAtThirty();
    suiteV03OvershootLearning();
    suiteV04CorrectionBounds();
    suiteV05DeterminismAndSixty();
    suiteV06ConfigurationIntegration();
    suiteV07RejectsClockRegression();

    std::cout << '\n';
    if (g_failures != 0) {
        std::cerr << "VIGIL-001: FAILED - " << g_failures << " of " << g_checks
                  << " checks failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "VIGIL-001: ok - " << g_checks << " checks, 0 failed\n";
    return EXIT_SUCCESS;
}

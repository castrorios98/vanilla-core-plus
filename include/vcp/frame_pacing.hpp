#pragma once

#include <cstdint>

namespace vcp {

// VIGIL-001 — precise frame pacing at the 30 Hz reference.
//
// SilentPatch documents a frame limiter correction, and the brief names frame
// limiter precision as the first candidate. The mechanism implemented here is
// independent: the frame budget comes from FramePacer's own target, the sleep is
// requested in pieces below the wait granularity, and the observed overshoot of
// the last sleeps is learned and subtracted from the next ones. No game address,
// no hook and no IO.
//
// Limitation: the model lives in units the caller supplies. Whether the runtime
// wait really overshoots, and by how much, is only known at the consumer.

struct FramePacingConfig {
    double target_fps{30.0};
    // Upper bound of the spin phase; lower values spend less CPU.
    double spin_budget_ms{1.5};
    // Cap on the learned wait overshoot that may be subtracted.
    double max_correction_ms{12.0};
};

enum class PacingStatus : std::uint8_t {
    Ok = 0,
    NotConfigured,
    NotFinite,
    BehindBudget,
    NegativeElapsed,
};

struct PacingPlan {
    PacingStatus status{PacingStatus::NotConfigured};
    double budget_ms{0.0};
    double remaining_ms{0.0};
    double correction_ms{0.0};
    double sleep_ms{0.0};
    double spin_ms{0.0};
    bool wait{false};

    bool ok() const noexcept { return status == PacingStatus::Ok; }
};

class FramePacer {
public:
    // target_fps must be within 1..1000, spin within 0..5 ms and the maximum
    // correction within 0..20 ms. A rejected value leaves the pacer untouched.
    bool configure(const FramePacingConfig& config) noexcept;

    // Plans one frame from the elapsed milliseconds since the previous one.
    // A plan never asks for more weight than the remaining budget.
    PacingPlan plan(double elapsed_ms) noexcept;

    // Caller reports the wait it asked for and the wait it measured. The
    // overshoot feeds an exponential average used as the next correction.
    bool reportSleep(double requested_ms, double actual_ms) noexcept;

    double budgetMs() const noexcept { return 1000.0 / config_.target_fps; }
    double correctionMs() const noexcept { return correction_ms_; }
    double totalSleepMs() const noexcept { return total_sleep_ms_; }
    std::uint64_t frames() const noexcept { return frames_; }
    std::uint64_t sleeps() const noexcept { return sleeps_; }
    std::uint64_t rejected() const noexcept { return rejected_; }
    bool configured() const noexcept { return configured_; }
    const FramePacingConfig& config() const noexcept { return config_; }

private:
    FramePacingConfig config_{};
    double correction_ms_{0.0};
    double total_sleep_ms_{0.0};
    std::uint64_t frames_{0};
    std::uint64_t sleeps_{0};
    std::uint64_t rejected_{0};
    bool configured_{false};
};

} // namespace vcp

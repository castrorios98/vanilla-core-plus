#include "vcp/frame_pacing.hpp"

#include <cmath>

namespace vcp {
namespace {

bool validConfig(const FramePacingConfig& config) noexcept {
    return std::isfinite(config.target_fps) &&
           config.target_fps >= 1.0 && config.target_fps <= 1000.0 &&
           config.spin_budget_ms >= 0.0 && config.spin_budget_ms <= 5.0 &&
           config.max_correction_ms >= 0.0 && config.max_correction_ms <= 20.0;
}

} // namespace

bool FramePacer::configure(const FramePacingConfig& config) noexcept {
    if (!validConfig(config)) {
        ++rejected_;
        return false;
    }
    config_ = config;
    correction_ms_ = 0.0;
    total_sleep_ms_ = 0.0;
    frames_ = 0;
    sleeps_ = 0;
    configured_ = true;
    return true;
}

PacingPlan FramePacer::plan(double elapsed_ms) noexcept {
    PacingPlan plan{};
    if (!configured_) {
        return plan;
    }
    plan.status = PacingStatus::NotFinite;
    plan.budget_ms = budgetMs();
    if (!std::isfinite(elapsed_ms)) {
        return plan;
    }

    if (elapsed_ms < 0.0) {
        plan.status = PacingStatus::NegativeElapsed;
        return plan;
    }
    const double remaining = plan.budget_ms - elapsed_ms;
    if (remaining <= 0.0) {
        plan.status = PacingStatus::BehindBudget;
        return plan;
    }

    // Never spend more weight than what is left, never more than the cap.
    plan.correction_ms = correction_ms_ < remaining ? correction_ms_ : remaining;
    const double available = remaining - plan.correction_ms;
    plan.spin_ms = config_.spin_budget_ms < available ? config_.spin_budget_ms : available;
    plan.sleep_ms = available - plan.spin_ms;
    plan.remaining_ms = remaining;
    plan.wait = (plan.sleep_ms + plan.spin_ms) > 0.0;
    plan.status = PacingStatus::Ok;
    ++frames_;
    return plan;
}

bool FramePacer::reportSleep(double requested_ms, double actual_ms) noexcept {
    if (!configured_ || !std::isfinite(requested_ms) || !std::isfinite(actual_ms) ||
        requested_ms < 0.0 || actual_ms < 0.0) {
        ++rejected_;
        return false;
    }
    const double overshoot = actual_ms > requested_ms ? actual_ms - requested_ms : 0.0;
    // Exponential average: priorities stability over one noisy sample.
    correction_ms_ = 0.5 * correction_ms_ + 0.5 * overshoot;
    if (correction_ms_ > config_.max_correction_ms) {
        correction_ms_ = config_.max_correction_ms;
    }
    total_sleep_ms_ += actual_ms;
    ++sleeps_;
    return true;
}

} // namespace vcp

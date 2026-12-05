#include "vcp/game_timer.hpp"

#include <cmath>

namespace vcp {

GameClockStatus GameClock::advance(double frame_ms) noexcept {
    if (!std::isfinite(frame_ms)) {
        return GameClockStatus::NotFinite;
    }
    if (frame_ms < 0.0) {
        return GameClockStatus::Negative;
    }
    if (saturated_) {
        return GameClockStatus::Saturated;
    }

    const double next = remainder_ms_ + frame_ms;
    if (!std::isfinite(next)) {
        saturated_ = true;
        return GameClockStatus::Saturated;
    }

    if (next >= static_cast<double>(kGameClockMaxWholeMs)) {
        whole_ms_ = kGameClockMaxWholeMs;
        remainder_ms_ = 0.0;
        ++frames_;
        saturated_ = true;
        return GameClockStatus::Saturated;
    }

    const double whole = std::floor(next);
    const double fraction = next - whole;
    const auto whole_part = static_cast<std::uint64_t>(whole);

    if (whole_ms_ > kGameClockMaxWholeMs - whole_part) {
        whole_ms_ = kGameClockMaxWholeMs;
        remainder_ms_ = 0.0;
        ++frames_;
        saturated_ = true;
        return GameClockStatus::Saturated;
    }

    whole_ms_ += whole_part;
    remainder_ms_ = fraction;
    ++frames_;
    return GameClockStatus::Ok;
}

void GameClock::reset() noexcept {
    whole_ms_ = 0;
    remainder_ms_ = 0.0;
    frames_ = 0;
    saturated_ = false;
}

double GameClock::total_ms() const noexcept {
    return static_cast<double>(whole_ms_) + remainder_ms_;
}

bool GameClock::completedPeriods(double period_ms, std::uint64_t& out) const noexcept {
    if (!std::isfinite(period_ms) || period_ms <= 0.0) {
        return false;
    }
    const double periods = total_ms() / period_ms;
    if (!std::isfinite(periods) || periods < 0.0) {
        return false;
    }
    const double whole = std::floor(periods);
    if (whole >= static_cast<double>(kGameClockMaxWholeMs)) {
        return false;
    }
    out = static_cast<std::uint64_t>(whole);
    return true;
}

} // namespace vcp

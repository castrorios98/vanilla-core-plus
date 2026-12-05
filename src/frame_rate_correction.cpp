#include "vcp/frame_rate_correction.hpp"

#include <cmath>

namespace vcp {
namespace {

bool usableTimeStep(double time_step) noexcept {
    return std::isfinite(time_step) && time_step >= kMinimumSupportedTimeStep &&
           time_step <= kMaximumSupportedTimeStep;
}

} // namespace

FrameRateScale makeFrameRateScale(double time_step) noexcept {
    FrameRateScale result{};
    if (!std::isfinite(time_step)) {
        result.status = FrameRateStatus::NotFinite;
        return result;
    }
    if (time_step < kMinimumSupportedTimeStep || time_step > kMaximumSupportedTimeStep) {
        result.status = FrameRateStatus::OutOfRange;
        return result;
    }
    result.scale = time_step / kReferenceTimeStep;
    if (!std::isfinite(result.scale) || result.scale <= 0.0) {
        result.status = FrameRateStatus::OutOfRange;
        result.scale = 0.0;
        return result;
    }
    result.frame_rate_hz = kReferenceFrameRateHz / result.scale;
    result.status = FrameRateStatus::Ok;
    return result;
}

bool LinearDeceleration::configure(double per_frame_at_reference) noexcept {
    if (!std::isfinite(per_frame_at_reference) || per_frame_at_reference <= 0.0) {
        return false;
    }
    per_frame_ = per_frame_at_reference;
    speed_ = 0.0;
    last_scale_ = 0.0;
    elapsed_ = 0.0;
    distance_ = 0.0;
    frames_ = 0;
    configured_ = true;
    return true;
}

bool LinearDeceleration::reset(double speed) noexcept {
    if (!configured_ || !std::isfinite(speed) || speed < 0.0) {
        return false;
    }
    speed_ = speed;
    last_scale_ = 0.0;
    elapsed_ = 0.0;
    distance_ = 0.0;
    frames_ = 0;
    return true;
}

bool LinearDeceleration::advance(double time_step) noexcept {
    if (!configured_ || !usableTimeStep(time_step)) {
        return false;
    }
    const auto scale = time_step / kReferenceTimeStep;
    const auto seconds = scale / kReferenceFrameRateHz;

    const auto before = speed_;
    const auto decrement = per_frame_ * scale;
    const auto after = before - decrement;
    speed_ = after > 0.0 ? after : 0.0;

    distance_ += (before + speed_) * 0.5 * seconds;
    elapsed_ += seconds;
    last_scale_ = scale;
    ++frames_;
    return true;
}

bool ExponentialDecay::configure(double per_frame_at_reference) noexcept {
    if (!std::isfinite(per_frame_at_reference) || per_frame_at_reference <= 0.0 ||
        per_frame_at_reference >= 1.0) {
        return false;
    }
    per_frame_ = per_frame_at_reference;
    speed_ = 0.0;
    last_scale_ = 0.0;
    elapsed_ = 0.0;
    distance_ = 0.0;
    frames_ = 0;
    configured_ = true;
    return true;
}

bool ExponentialDecay::reset(double speed) noexcept {
    if (!configured_ || !std::isfinite(speed) || speed < 0.0) {
        return false;
    }
    speed_ = speed;
    last_scale_ = 0.0;
    elapsed_ = 0.0;
    distance_ = 0.0;
    frames_ = 0;
    return true;
}

bool ExponentialDecay::advance(double time_step) noexcept {
    if (!configured_ || !usableTimeStep(time_step)) {
        return false;
    }
    const auto scale = time_step / kReferenceTimeStep;
    const auto seconds = scale / kReferenceFrameRateHz;
    // At the 30 Hz reference the correction is preserved bit for bit.
    const auto factor = scale == 1.0 ? per_frame_ : std::pow(per_frame_, scale);

    const auto before = speed_;
    speed_ = before * factor;
    distance_ += (before + speed_) * 0.5 * seconds;
    elapsed_ += seconds;
    last_scale_ = scale;
    ++frames_;
    return true;
}

} // namespace vcp

#pragma once

#include <cstdint>

namespace vcp {

// Frame-rate correction for a documented GTA SA 1.0 US defect.
//
// Reference behavior (research only, no code copied):
// GTAmodding/FramerateVigilante @ 5f8191f7308e1d7623768b396f867a8a2cccf27d,
// MIT License, Copyright (c) 2023 GTA modding. The upstream mod normalizes
// per-frame constants with `ms_fTimeStep / (50.0f / 30.0f)`, which is exactly
// 1.0 at the 30 Hz reference and 0.5 at 60 Hz.
//
// This module is a candidate correction. It installs no hook, reads no game
// memory and is not wired into the ASI entry point. It only computes values a
// future, separately authorized adapter may use.

// The engine time step at the 30 Hz reference, in the units used by the
// documented correction sites.
inline constexpr double kReferenceFrameRateHz = 30.0;
inline constexpr double kReferenceTimeStep = 50.0 / 30.0;

// Supported observation window: 240 Hz down to 7.5 Hz. Values outside are
// rejected instead of being silently clamped, because a stale or corrupted
// time step must not produce a confident correction.
inline constexpr double kMinimumSupportedTimeStep = kReferenceTimeStep / 8.0;
inline constexpr double kMaximumSupportedTimeStep = kReferenceTimeStep * 4.0;

enum class FrameRateStatus : std::uint8_t {
    Ok = 0,
    NotFinite,
    OutOfRange,
};

struct FrameRateScale {
    FrameRateStatus status{FrameRateStatus::NotFinite};
    // 1.0 at 30 Hz, 0.75 at 40 Hz, 0.5 at 60 Hz.
    double scale{0.0};
    double frame_rate_hz{0.0};

    bool ok() const noexcept { return status == FrameRateStatus::Ok; }
};

// Converts one raw engine time step into the dimensionless correction scale.
// Never clamps: an unusable time step yields a non-Ok status and scale 0.
FrameRateScale makeFrameRateScale(double time_step) noexcept;

// Linear deceleration whose total decrement over one second of game time is
// independent of the frame rate. At 30 Hz every step reproduces the vanilla
// per-frame decrement exactly; at 40 Hz and 60 Hz the decrement is split over
// more frames so the reference stop time is preserved.
class LinearDeceleration {
public:
    // per_frame_at_reference is the vanilla decrement applied once per frame
    // at 30 Hz (the `0.9f`-style constant of the documented correction).
    bool configure(double per_frame_at_reference) noexcept;

    // Restarts the simulation at a non-negative speed.
    bool reset(double speed) noexcept;

    // Advances one frame. The state is not modified when the time step is
    // rejected, so a faulty sample cannot corrupt a valid simulation.
    bool advance(double time_step) noexcept;

    double speed() const noexcept { return speed_; }
    double per_frame_at_reference() const noexcept { return per_frame_; }
    double last_scale() const noexcept { return last_scale_; }
    double elapsed_seconds() const noexcept { return elapsed_; }
    double distance() const noexcept { return distance_; }
    std::uint64_t frames() const noexcept { return frames_; }
    bool configured() const noexcept { return configured_; }

private:
    double per_frame_{0.0};
    double speed_{0.0};
    double last_scale_{0.0};
    double elapsed_{0.0};
    double distance_{0.0};
    std::uint64_t frames_{0};
    bool configured_{false};
};

// Exponential decay with the same frame-rate independence guarantee. The
// upstream sketch of this behavior normalizes with `p^(ts / normalizer)`, which
// is `p` per reference frame at 30 Hz. Applying `p^scale` per frame keeps the
// decay per second identical at 30, 40 and 60 Hz instead of decaying faster at
// higher frame rates.
class ExponentialDecay {
public:
    // per_frame_at_reference is the fraction of speed kept per 30 Hz frame;
    // strictly between 0 and 1 (the documented sketch uses 0.95).
    bool configure(double per_frame_at_reference) noexcept;

    // Restarts the simulation at a non-negative speed.
    bool reset(double speed) noexcept;

    // Advances one frame. The state is not modified when the time step is
    // rejected, so a faulty sample cannot corrupt a valid simulation.
    bool advance(double time_step) noexcept;

    double speed() const noexcept { return speed_; }
    double per_frame_at_reference() const noexcept { return per_frame_; }
    double last_scale() const noexcept { return last_scale_; }
    double elapsed_seconds() const noexcept { return elapsed_; }
    double distance() const noexcept { return distance_; }
    std::uint64_t frames() const noexcept { return frames_; }
    bool configured() const noexcept { return configured_; }

private:
    double per_frame_{0.0};
    double speed_{0.0};
    double last_scale_{0.0};
    double elapsed_{0.0};
    double distance_{0.0};
    std::uint64_t frames_{0};
    bool configured_{false};
};

} // namespace vcp

#pragma once

#include <cstdint>

namespace vcp {

// AIM-001 — vertical mouse sensitivity normalization.
//
// SilentPatch lists a vertical mouse sensitivity fix among its corrections; the
// brief names it as the second candidate. This module implements the mechanism
// independently, as a pure function of the aspect ratio, and makes no claim that
// it reproduces the upstream constant.
//
// With compensation enabled, the vertical delta is scaled by
// reference_aspect / aspect, so a 16:9 view turns vertically by the same
// fraction of a full turn as at 4:3. The horizontal delta is never touched.

struct AimSensitivityConfig {
    bool compensate_aspect{false};
    double reference_aspect{4.0 / 3.0};
};

enum class AimStatus : std::uint8_t {
    Ok = 0,
    InvalidInput,
    InvalidConfig,
};

struct AimDelta {
    double dx{0.0};
    double dy{0.0};
    AimStatus status{AimStatus::Ok};

    bool ok() const noexcept { return status == AimStatus::Ok; }
};

// aspect is the viewport width / height. Supported range is 1.0..3.0; values
// outside, or a non-finite input, are rejected instead of clamped.
AimDelta scaleAimDelta(double dx, double dy, double aspect,
                       const AimSensitivityConfig& config) noexcept;

} // namespace vcp

#include "vcp/aim_sensitivity.hpp"

#include <cmath>

namespace vcp {

AimDelta scaleAimDelta(double dx, double dy, double aspect,
                       const AimSensitivityConfig& config) noexcept {
    AimDelta delta{};
    if (!std::isfinite(dx) || !std::isfinite(dy)) {
        delta.status = AimStatus::InvalidInput;
        return delta;
    }

    delta.dx = dx;
    delta.dy = dy;
    if (!config.compensate_aspect) {
        return delta; // original behavior is preserved
    }
    if (!std::isfinite(config.reference_aspect) || config.reference_aspect <= 0.0) {
        return AimDelta{0.0, 0.0, AimStatus::InvalidConfig};
    }
    if (!std::isfinite(aspect) || aspect < 1.0 || aspect > 3.0) {
        return AimDelta{0.0, 0.0, AimStatus::InvalidConfig};
    }

    delta.dy = dy * (config.reference_aspect / aspect);
    return delta;
}

} // namespace vcp

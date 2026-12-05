#include "vcp/distant_lights.hpp"

#include <cmath>

namespace vcp {
namespace {

constexpr float kDegreesToRadians = 3.14159265358979323846f / 180.0f;
// The public index field is 16-bit; larger inputs are refused, not truncated.
constexpr std::size_t kMaximumIndexedLights = 65535;

bool finiteValue(float value) noexcept {
    return std::isfinite(value);
}

} // namespace

bool DistantLightSelector::configure(const DistantLightConfig& config) noexcept {
    const auto& c = config;
    if (!finiteValue(c.full_brightness_m) || !finiteValue(c.cull_m) ||
        !finiteValue(c.lod1_m) || !finiteValue(c.lod2_m) ||
        !finiteValue(c.horizontal_half_fov_deg) ||
        !finiteValue(c.reference_corona_px) || !finiteValue(c.min_corona_px) ||
        !finiteValue(c.max_corona_px)) {
        return false;
    }
    if (c.full_brightness_m <= 0.0f || c.cull_m <= c.full_brightness_m) {
        return false;
    }
    if (c.lod1_m <= c.full_brightness_m || c.lod1_m >= c.cull_m) {
        return false;
    }
    if (c.lod2_m <= c.lod1_m || c.lod2_m >= c.cull_m) {
        return false;
    }
    if (c.horizontal_half_fov_deg < 5.0f || c.horizontal_half_fov_deg > 85.0f) {
        return false;
    }
    if (c.reference_corona_px < 0.5f || c.reference_corona_px > 128.0f) {
        return false;
    }
    if (c.min_corona_px <= 0.0f || c.min_corona_px > c.reference_corona_px) {
        return false;
    }
    if (c.max_corona_px < c.reference_corona_px || c.max_corona_px > 256.0f) {
        return false;
    }
    if (c.max_lights == 0 || c.max_lights > kMaxLights) {
        return false;
    }
    config_ = config;
    configured_ = true;
    return true;
}

std::size_t DistantLightSelector::select(const DistantLightCamera& camera,
                                         const DistantLight* lights, std::size_t count,
                                         DistantLightOutput* out,
                                         std::size_t out_capacity) noexcept {
    if (!configured_ || lights == nullptr || out == nullptr || count == 0 ||
        out_capacity == 0 || count > kMaximumIndexedLights) {
        return 0;
    }

    const std::size_t budget = config_.max_lights < out_capacity
                                   ? config_.max_lights
                                   : out_capacity;
    const float cull_sq = config_.cull_m * config_.cull_m;
    const float tan_half =
        std::tan(config_.horizontal_half_fov_deg * kDegreesToRadians);
    const float fade_span = config_.cull_m - config_.full_brightness_m;

    std::size_t written = 0;
    for (std::size_t i = 0; i < count; ++i) {
        ++considered_;
        const DistantLight& light = lights[i];
        const float dx = light.x - camera.px;
        const float dy = light.y - camera.py;
        const float dz = light.z - camera.pz;
        const float distance_sq = dx * dx + dy * dy + dz * dz;

        // NaN also lands here: an unusable light is culled, never drawn.
        if (!(distance_sq <= cull_sq)) {
            ++culled_distance_;
            continue;
        }

        const float forward = dx * camera.fx + dy * camera.fy + dz * camera.fz;
        const float lateral = dx * camera.rx + dy * camera.ry + dz * camera.rz;
        if (!(forward > 0.0f)) {
            ++culled_frustum_;
            continue;
        }
        const float lateral_limit = forward * tan_half;
        if (!(lateral <= lateral_limit && lateral >= -lateral_limit)) {
            ++culled_frustum_;
            continue;
        }

        // Budget is applied before the square root, so overflow lights cost
        // one dot product and nothing else.
        if (written >= budget) {
            ++dropped_budget_;
            continue;
        }

        const float distance = std::sqrt(distance_sq);
        ++square_roots_;

        float alpha = 1.0f;
        if (distance > config_.full_brightness_m) {
            const float t = (distance - config_.full_brightness_m) / fade_span;
            alpha = 1.0f - t * t;
        }
        alpha *= light.intensity;
        if (!(alpha > 0.0f)) {
            ++culled_subpixel_;
            continue;
        }
        if (alpha > 1.0f) {
            alpha = 1.0f;
        }

        // Inverse-distance approximation calibrated at full_brightness_m; it is
        // deliberately not a replacement for RenderWare's projection.
        float size_px = config_.reference_corona_px *
                        (light.radius > 0.0f ? light.radius / 1.5f : 0.0f) *
                        (config_.full_brightness_m / distance);
        if (size_px > config_.max_corona_px) {
            size_px = config_.max_corona_px;
        }
        if (!(size_px >= config_.min_corona_px)) {
            ++culled_subpixel_;
            continue;
        }

        const std::uint8_t lod =
            distance <= config_.lod1_m ? 0 : (distance <= config_.lod2_m ? 1 : 2);
        out[written] = DistantLightOutput{static_cast<std::uint16_t>(i), lod, alpha,
                                          size_px, distance};
        ++written;
    }
    return written;
}

void DistantLightSelector::resetCounters() noexcept {
    considered_ = 0;
    culled_distance_ = 0;
    culled_frustum_ = 0;
    culled_subpixel_ = 0;
    dropped_budget_ = 0;
    square_roots_ = 0;
}

} // namespace vcp

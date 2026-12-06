#include "vcp/distant_lights.hpp"

#include <algorithm>
#include <cmath>

namespace vcp {
namespace {

constexpr float kDegreesToRadians = 3.14159265358979323846f / 180.0f;

bool finiteValue(float value) noexcept {
    return std::isfinite(value);
}

} // namespace

bool DistantLightSystem::configure(const DistantLightConfig& config) noexcept {
    const auto& c = config;
    if (!finiteValue(c.full_brightness_m) || !finiteValue(c.cull_m) ||
        !finiteValue(c.lod1_m) || !finiteValue(c.lod2_m) ||
        !finiteValue(c.horizontal_half_fov_deg) ||
        !finiteValue(c.reference_corona_px) || !finiteValue(c.min_corona_px) ||
        !finiteValue(c.max_corona_px)) {
        return false;
    }
    if (!std::isfinite(c.fade_out_seconds) || c.fade_out_seconds <= 0.0) {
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

void DistantLightSystem::clearHash() noexcept {
    for (std::size_t i = 0; i < kHashCapacity; ++i) {
        hash_[i].id = 0;
        hash_[i].slot = -1;
    }
}

std::int32_t DistantLightSystem::findSlot(std::uint32_t id) noexcept {
    const std::uint32_t start = (id * 2654435761u) & (kHashCapacity - 1u);
    std::size_t probes = 0;
    for (std::size_t p = 0; p < kHashCapacity; ++p) {
        ++hash_probes_;
        ++probes;
        const std::size_t index = (start + p) & (kHashCapacity - 1u);
        if (hash_[index].slot == -1) {
            return -1; // empty bucket: id is not present
        }
        if (hash_[index].id == id) {
            return hash_[index].slot;
        }
        if (probes >= kMaxProbes) {
            ++hash_probe_overflow_;
            return -2; // probe bound exceeded: caller falls back to a linear scan
        }
    }
    return -1;
}

void DistantLightSystem::insertHash(std::uint32_t id, std::int32_t slot) noexcept {
    const std::uint32_t start = (id * 2654435761u) & (kHashCapacity - 1u);
    for (std::size_t p = 0; p < kHashCapacity; ++p) {
        ++hash_probes_;
        const std::size_t index = (start + p) & (kHashCapacity - 1u);
        if (hash_[index].slot == -1 || hash_[index].id == id) {
            hash_[index].id = id;
            hash_[index].slot = slot;
            return;
        }
    }
    // Table is kept at load factor <= 0.5, so an empty bucket is always found
    // within the probe bound; this is unreachable in practice.
}

std::int32_t DistantLightSystem::findEmptySlot() noexcept {
    for (std::size_t i = 0; i < kMaxLights; ++i) {
        if (!slots_[i].occupied) {
            return static_cast<std::int32_t>(i);
        }
    }
    return -1;
}

void DistantLightSystem::freeSlot(std::size_t slot) noexcept {
    slots_[slot] = Slot{};
    --slot_count_;
    ++faded_out_;
}

bool DistantLightSystem::validLight(const DistantLight& light) noexcept {
    return finiteValue(light.x) && finiteValue(light.y) && finiteValue(light.z) &&
           finiteValue(light.radius) && finiteValue(light.intensity) &&
           light.radius >= 0.0f;
}

float DistantLightSystem::distanceAlpha(float distance) const noexcept {
    const float span = config_.cull_m - config_.full_brightness_m;
    float t = (distance - config_.full_brightness_m) / span;
    t = std::clamp(t, 0.0f, 1.0f);
    const float s = t * t * (3.0f - 2.0f * t); // smoothstep
    return 1.0f - s; // 1 at full brightness, 0 at cull
}

float DistantLightSystem::fadeOutMultiplier(const Slot& slot, double now) const noexcept {
    const double elapsed = now - slot.fade_start;
    double ft = elapsed / config_.fade_out_seconds;
    ft = std::clamp(ft, 0.0, 1.0);
    return static_cast<float>(1.0 - ft); // 1 at fade start, 0 at fade end
}

std::uint8_t DistantLightSystem::lodFor(float distance) const noexcept {
    if (distance <= config_.lod1_m) {
        return 0;
    }
    if (distance <= config_.lod2_m) {
        return 1;
    }
    return 2;
}

float DistantLightSystem::sizePx(float distance, float radius) const noexcept {
    if (distance <= 0.0f) {
        return config_.max_corona_px;
    }
    float size = config_.reference_corona_px *
                 (radius / 1.5f) *
                 (config_.full_brightness_m / distance);
    if (size > config_.max_corona_px) {
        size = config_.max_corona_px;
    }
    return size;
}

std::size_t DistantLightSystem::update(const DistantLightCamera& camera, double now,
                                       const DistantLight* lights, std::size_t count,
                                       DistantLightOutput* out,
                                       std::size_t out_capacity) noexcept {
    if (!configured_ || out == nullptr || out_capacity == 0) {
        return 0;
    }
    if (lights == nullptr && count > 0) {
        return 0;
    }

    const float cull_sq = config_.cull_m * config_.cull_m;
    const float tan_half =
        std::tan(config_.horizontal_half_fov_deg * kDegreesToRadians);

    // Rebuild the id -> slot hash from the slots alive at the start of the frame.
    // Rebuilding each frame avoids tombstones and keeps probe bounds trivial.
    clearHash();
    for (std::size_t i = 0; i < kMaxLights; ++i) {
        if (slots_[i].occupied) {
            insertHash(slots_[i].id, static_cast<std::int32_t>(i));
        }
    }

    bool refreshed[kMaxLights]{};

    for (std::size_t i = 0; i < count; ++i) {
        ++considered_;
        const DistantLight& light = lights[i];
        if (!validLight(light)) {
            ++culled_invalid_;
            continue;
        }

        const float dx = light.x - camera.px;
        const float dy = light.y - camera.py;
        const float dz = light.z - camera.pz;
        const float distance_sq = dx * dx + dy * dy + dz * dz;

        // NaN/inf distances fail `distance_sq <= cull_sq` and are culled.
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

        ++eligible_;

        const float distance = std::sqrt(distance_sq);

        // Stable identity: refresh an existing slot for this id.
        std::int32_t slot = findSlot(light.id);
        if (slot < 0) {
            // Hash probe bound exceeded: fall back to a linear scan so identity
            // is never lost, even in the worst-case hash scenario.
            slot = -1;
            for (std::size_t s = 0; s < kMaxLights; ++s) {
                if (slots_[s].occupied && slots_[s].id == light.id) {
                    slot = static_cast<std::int32_t>(s);
                    break;
                }
            }
        }

        if (slot >= 0) {
            if (refreshed[static_cast<std::size_t>(slot)]) {
                ++duplicates_;
                continue; // same id already admitted this frame: keep the first
            }
            Slot& s = slots_[static_cast<std::size_t>(slot)];
            s.id = light.id;
            s.occupied = true;
            s.fading_out = false;
            s.light = light;
            s.index = static_cast<std::uint16_t>(i);
            s.last_seen = now;
            s.distance_m = distance;
            refreshed[static_cast<std::size_t>(slot)] = true;
        } else {
            // New identity: admission is deferred when the budget is full.
            if (slot_count_ >= config_.max_lights) {
                ++deferred_;
                continue;
            }
            const std::int32_t empty = findEmptySlot();
            if (empty < 0) {
                ++deferred_;
                continue;
            }
            Slot& s = slots_[static_cast<std::size_t>(empty)];
            s.id = light.id;
            s.occupied = true;
            s.fading_out = false;
            s.light = light;
            s.index = static_cast<std::uint16_t>(i);
            s.last_seen = now;
            s.distance_m = distance;
            insertHash(light.id, empty);
            ++slot_count_;
            ++admitted_;
            refreshed[static_cast<std::size_t>(empty)] = true;
        }
    }

    // Position/visibility invalidation: lights not seen this frame begin a
    // time-based fade out; slots whose fade completes are freed.
    for (std::size_t i = 0; i < kMaxLights; ++i) {
        Slot& s = slots_[i];
        if (!s.occupied) {
            continue;
        }
        if (!refreshed[i]) {
            if (!s.fading_out) {
                s.fading_out = true;
                s.fade_start = now;
            }
            const double elapsed = now - s.fade_start;
            if (elapsed >= config_.fade_out_seconds) {
                freeSlot(i);
            }
        }
    }

    // Emit outputs for slots that still have visible alpha, in slot order.
    std::size_t written = 0;
    for (std::size_t i = 0; i < kMaxLights && written < out_capacity; ++i) {
        Slot& s = slots_[i];
        if (!s.occupied) {
            continue;
        }

        float alpha = distanceAlpha(s.distance_m) * s.light.intensity;
        if (s.fading_out) {
            alpha *= fadeOutMultiplier(s, now);
        }
        if (alpha > 1.0f) {
            alpha = 1.0f;
        }
        if (!(alpha > 0.0f)) {
            // Fully faded: release the slot so a deferred light can enter.
            freeSlot(i);
            continue;
        }

        out[written] = DistantLightOutput{
            s.id,
            s.index,
            lodFor(s.distance_m),
            alpha,
            sizePx(s.distance_m, s.light.radius),
            s.distance_m,
        };
        ++written;
    }
    return written;
}

void DistantLightSystem::resetCounters() noexcept {
    considered_ = 0;
    eligible_ = 0;
    admitted_ = 0;
    deferred_ = 0;
    duplicates_ = 0;
    culled_distance_ = 0;
    culled_frustum_ = 0;
    culled_invalid_ = 0;
    faded_out_ = 0;
    hash_probes_ = 0;
    hash_probe_overflow_ = 0;
}

} // namespace vcp

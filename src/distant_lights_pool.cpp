#include "vcp/distant_lights_pool.hpp"

#include <cmath>
#include <limits>

namespace vcp {
namespace {

constexpr float kDegreesToRadians = 3.14159265358979323846f / 180.0f;
constexpr std::uint32_t kHashMultiplier = 2654435761u;

bool finiteFloat(float value) noexcept { return std::isfinite(value); }
bool finiteDouble(double value) noexcept { return std::isfinite(value); }

} // namespace

bool valid_fade_params(const FadeParams& params) noexcept {
    return finiteDouble(params.max_dt_s) && params.max_dt_s > 0.0 &&
           finiteDouble(params.fade_in_s) && params.fade_in_s > 0.0 &&
           finiteDouble(params.fade_out_s) && params.fade_out_s > 0.0;
}

bool advance_fade(double& opacity, double target, double dt_s, const FadeParams& params,
                  FadePolicy policy) noexcept {
    if (!valid_fade_params(params)) return false;
    if (!(target == 0.0 || target == 1.0)) return false;
    if (!finiteDouble(dt_s) || dt_s <= 0.0) return false; // pause, backwards, garbage
    if (policy != FadePolicy::Clamp && policy != FadePolicy::Discard) return false;
    double step = dt_s;
    if (step > params.max_dt_s) {
        if (policy == FadePolicy::Discard) return false;
        step = params.max_dt_s;
    }
    double value = opacity;
    if (!finiteDouble(value)) value = 0.0;
    if (value < 0.0) value = 0.0;
    if (value > 1.0) value = 1.0;

    const double rate = 1.0 / (target > 0.5 ? params.fade_in_s : params.fade_out_s);
    const double delta = rate * step;
    if (target > value) {
        value = value + delta > 1.0 ? 1.0 : value + delta;
    } else if (target < value) {
        value = value - delta < 0.0 ? 0.0 : value - delta;
    }
    opacity = value;
    return true;
}

bool DistantLightPool::better(const Candidate& a, const Candidate& b) noexcept {
    // Total order: higher score first, ties by lower identity. This is what makes
    // the chosen set independent of the caller's input order.
    if (a.score != b.score) return a.score > b.score;
    return a.id < b.id;
}

bool DistantLightPool::configure(const PoolConfig& config) noexcept {
    if (config.capacity == 0 || config.capacity > kMaxPool) return false;
    if (!finiteDouble(config.resident_margin) || config.resident_margin < 1.0 ||
        config.resident_margin > 4.0) {
        return false;
    }
    if (!finiteDouble(config.replace_bonus) || config.replace_bonus < 0.0 ||
        config.replace_bonus > 1.0) {
        return false;
    }
    if (config.policy != FadePolicy::Clamp && config.policy != FadePolicy::Discard) return false;
    if (!valid_fade_params(config.fade)) return false;
    if (!selector_.configure(config.selection)) return false;

    config_ = config;
    configured_ = true;
    tan_half_ = std::tan(static_cast<float>(config.selection.horizontal_half_fov_deg) *
                         kDegreesToRadians);
    cull_sq_ = config.selection.cull_m * config.selection.cull_m;
    for (auto& slot : slots_) slot = Slot{};
    for (auto& candidate : chosen_) candidate = Candidate{};
    for (auto& entry : index_) entry = IndexEntry{};
    chosen_count_ = 0;
    pending_count_ = 0;
    veto_count_ = 0;
    active_ = 0;
    fading_ = 0;
    pool_identity_ = 1;
    return true;
}

void DistantLightPool::reset() noexcept {
    for (auto& slot : slots_) {
        std::uint32_t generation = slot.generation;
        // Generations stay monotonic across a reset, so old handles fail.
        if (generation != std::numeric_limits<std::uint32_t>::max()) ++generation;
        if (generation == 0) generation = 1;
        slot = Slot{};
        slot.generation = generation;
    }
    for (auto& candidate : chosen_) candidate = Candidate{};
    for (auto& entry : index_) entry = IndexEntry{};
    chosen_count_ = 0;
    pending_count_ = 0;
    veto_count_ = 0;
    active_ = 0;
    fading_ = 0;
    pool_identity_ = pool_identity_ == std::numeric_limits<std::uint32_t>::max()
                         ? 1u
                         : pool_identity_ + 1;
}

void DistantLightPool::rebuildIndex() noexcept {
    for (auto& entry : index_) entry = IndexEntry{};
    for (std::size_t i = 0; i < config_.capacity; ++i) {
        const Slot& slot = slots_[i];
        if (slot.state == SlotState::Free || slot.id == 0) continue;
        std::size_t position = (slot.id * kHashMultiplier) & (kIndexSize - 1);
        // Bounded probe: the pool never holds more than capacity identities.
        for (std::size_t probe = 0; probe < kIndexSize; ++probe) {
            IndexEntry& entry = index_[(position + probe) & (kIndexSize - 1)];
            if (entry.id == 0) {
                entry.id = slot.id;
                entry.slot = static_cast<std::uint32_t>(i) + 1;
                break;
            }
            if (entry.id == slot.id) break; // duplicate identity: first wins
        }
    }
}

DistantLightPool::Slot* DistantLightPool::find(std::uint32_t id) noexcept {
    if (id == 0) return nullptr;
    const std::size_t position = (id * kHashMultiplier) & (kIndexSize - 1);
    for (std::size_t probe = 0; probe < kIndexSize; ++probe) {
        const IndexEntry& entry = index_[(position + probe) & (kIndexSize - 1)];
        if (entry.id == 0) return nullptr;
        if (entry.id != id) continue;
        ++probes_;
        return &slots_[entry.slot - 1];
    }
    return nullptr;
}

const DistantLightPool::Slot* DistantLightPool::find(std::uint32_t id) const noexcept {
    return const_cast<DistantLightPool*>(this)->find(id);
}

DistantLightPool::Slot* DistantLightPool::findLinear(std::uint32_t id) noexcept {
    for (std::size_t i = 0; i < config_.capacity; ++i) {
        ++probes_;
        if (slots_[i].state != SlotState::Free && slots_[i].id == id) return &slots_[i];
    }
    return nullptr;
}

// Mirrors RENDER-001's formula. The 388-check selector stays the reference;
// tests compare both on the same inputs instead of assuming parity.
bool DistantLightPool::evaluate(const DistantLightCamera& camera, const DistantLight& light,
                                float cull_m, float& score, std::uint8_t& lod, float& size_px,
                                float& distance_m) const noexcept {
    const auto& c = config_.selection;
    const float dx = light.x - camera.px;
    const float dy = light.y - camera.py;
    const float dz = light.z - camera.pz;
    const float distance_sq = dx * dx + dy * dy + dz * dz;
    if (!(distance_sq <= cull_m * cull_m)) return false;
    const float forward = dx * camera.fx + dy * camera.fy + dz * camera.fz;
    if (!(forward > 0.0f)) return false;
    const float lateral = dx * camera.rx + dy * camera.ry + dz * camera.rz;
    const float limit = forward * tan_half_;
    if (!(lateral <= limit && lateral >= -limit)) return false;

    const float distance = std::sqrt(distance_sq);
    float alpha = 1.0f;
    if (distance > c.full_brightness_m) {
        const float span = cull_m - c.full_brightness_m;
        const float t = (distance - c.full_brightness_m) / span;
        alpha = 1.0f - t * t;
    }
    alpha *= light.intensity;
    if (!(alpha > 0.0f)) return false;
    if (alpha > 1.0f) alpha = 1.0f;

    float pixels = c.reference_corona_px *
                   (light.radius > 0.0f ? light.radius / 1.5f : 0.0f) *
                   (c.full_brightness_m / distance);
    if (pixels > c.max_corona_px) pixels = c.max_corona_px;
    if (!(pixels >= c.min_corona_px)) return false;

    // Finite, bounded and higher for closer, brighter lights.
    const float near_weight = 1.0f - distance / cull_m;
    const double value = static_cast<double>(alpha) * static_cast<double>(near_weight);
    if (!std::isfinite(value)) return false;
    score = static_cast<float>(value);
    lod = distance <= c.lod1_m ? 0 : (distance <= c.lod2_m ? 1 : 2);
    size_px = pixels;
    distance_m = distance;
    return true;
}

bool DistantLightPool::eligibleResident(const Slot& slot,
                                        const DistantLightCamera& camera) const noexcept {
    const float dx = slot.x - camera.px;
    const float dy = slot.y - camera.py;
    const float dz = slot.z - camera.pz;
    const float distance_sq = dx * dx + dy * dy + dz * dz;
    const float margin = static_cast<float>(config_.resident_margin);
    if (!(distance_sq <= cull_sq_ * margin * margin)) return false;
    const float forward = dx * camera.fx + dy * camera.fy + dz * camera.fz;
    if (!(forward > 0.0f)) return false;
    const float lateral = dx * camera.rx + dy * camera.ry + dz * camera.rz;
    const float limit = forward * tan_half_;
    return lateral <= limit && lateral >= -limit;
}

bool DistantLightPool::insert(Candidate candidate) noexcept {
    const bool full = chosen_count_ >= config_.capacity;
    // Reject a candidate that cannot enter the top of the order without touching
    // the set. This keeps the common frame close to O(count) instead of O(count*B).
    if (full && !better(candidate, chosen_[chosen_count_ - 1])) {
        ++deferred_;
        return false;
    }
    // Dedup by identity: a duplicate keeps the better score only.
    for (std::size_t i = 0; i < chosen_count_; ++i) {
        if (chosen_[i].id != candidate.id) continue;
        if (better(candidate, chosen_[i])) chosen_[i] = candidate;
        return true;
    }
    std::size_t position = chosen_count_;
    if (full) position = chosen_count_ - 1; // displace the worst
    while (position > 0 && better(candidate, chosen_[position - 1])) {
        chosen_[position] = chosen_[position - 1];
        --position;
    }
    chosen_[position] = candidate;
    if (!full) ++chosen_count_;
    return true;
}

DistantLightPool::Slot* DistantLightPool::acquire(const Candidate& candidate) noexcept {
    if (candidate.id == 0) return nullptr;
    for (std::size_t i = 0; i < config_.capacity; ++i) {
        Slot& slot = slots_[i];
        if (slot.state != SlotState::Free) continue;
        // A slot at the generation limit is never reused: fail closed.
        if (slot.generation == std::numeric_limits<std::uint32_t>::max()) continue;
        const std::uint32_t generation = slot.generation == 0 ? 1u : slot.generation;
        slot = Slot{};
        slot.generation = generation;
        slot.id = candidate.id;
        slot.state = SlotState::Active;
        slot.opacity = 0.0; // authoritative: fades in from dark
        slot.lod = candidate.lod;
        slot.size_px = candidate.size_px;
        slot.distance_m = candidate.distance_m;
        slot.score = static_cast<float>(candidate.score);
        slot.x = candidate.x;
        slot.y = candidate.y;
        slot.z = candidate.z;
        slot.radius = candidate.radius;
        slot.intensity = candidate.intensity;
        return &slot;
    }
    return nullptr;
}

bool DistantLightPool::update(double dt_s, const DistantLightCamera& camera,
                              const IdentifiedLight* lights, std::size_t count) noexcept {
    if (!configured_) return false;
    if (!finiteDouble(dt_s) || dt_s < 0.0) return false;
    if (count > 0 && lights == nullptr) return false;
    if (!finiteFloat(camera.px) || !finiteFloat(camera.py) || !finiteFloat(camera.pz) ||
        !finiteFloat(camera.fx) || !finiteFloat(camera.fy) || !finiteFloat(camera.fz) ||
        !finiteFloat(camera.rx) || !finiteFloat(camera.ry) || !finiteFloat(camera.rz)) {
        return false;
    }

    pending_count_ = 0;
    chosen_count_ = 0;
    rebuildIndex();

    const auto& selection = config_.selection;
    const float cull_ext = selection.cull_m * static_cast<float>(config_.resident_margin);

    // Lifts a veto only when the caller stops offering the identity.
    std::size_t keptVetoes = 0;
    for (std::size_t v = 0; v < veto_count_; ++v) {
        bool present = false;
        for (std::size_t i = 0; i < count; ++i) {
            if (lights[i].id == veto_ids_[v]) {
                present = true;
                break;
            }
        }
        if (present) veto_ids_[keptVetoes++] = veto_ids_[v];
    }
    veto_count_ = keptVetoes;
    for (std::size_t i = 0; i < count; ++i) ++examined_;

    // 1. Refresh the snapshot of every resident the caller is still offering.
    for (std::size_t i = 0; i < count; ++i) {
        const IdentifiedLight& entry = lights[i];
        if (entry.id == 0) continue;
        Slot* slot = find(entry.id);
        if (!slot) continue;
        slot->x = entry.light.x;
        slot->y = entry.light.y;
        slot->z = entry.light.z;
        slot->radius = entry.light.radius;
        slot->intensity = entry.light.intensity;
    }

    // 2. Residents. Identities absent from the input keep their snapshot for one
    //    frame. The wider radius is the hysteresis at the cull distance.
    std::size_t used = 0;
    for (std::size_t i = 0; i < config_.capacity; ++i) {
        Slot& slot = slots_[i];
        if (slot.state == SlotState::Free) continue;
        ++used;
        if (slot.state == SlotState::Retired) continue;
        if (!eligibleResident(slot, camera)) {
            slot.state = SlotState::Fading;
            continue;
        }
        DistantLight light{};
        light.x = slot.x;
        light.y = slot.y;
        light.z = slot.z;
        light.radius = slot.radius;
        light.intensity = slot.intensity;
        float score = 0.0f;
        std::uint8_t lod = 0;
        float size_px = 0.0f;
        float distance_m = 0.0f;
        if (!evaluate(camera, light, cull_ext, score, lod, size_px, distance_m)) {
            slot.state = SlotState::Fading;
            continue;
        }
        Candidate candidate{};
        candidate.id = slot.id;
        candidate.resident = true;
        candidate.score = static_cast<double>(score) + config_.replace_bonus;
        candidate.lod = lod;
        candidate.size_px = size_px;
        candidate.distance_m = distance_m;
        candidate.x = slot.x;
        candidate.y = slot.y;
        candidate.z = slot.z;
        candidate.radius = slot.radius;
        candidate.intensity = slot.intensity;
        insert(candidate);
    }

    // 3. Full enumeration of the input: every usable light is scored, so the
    //    chosen set is the true top of the order, not the first ones seen.
    for (std::size_t i = 0; i < count; ++i) {
        const IdentifiedLight& entry = lights[i];
        if (entry.id == 0) continue;
        if (find(entry.id) != nullptr) continue; // dedup against residents
        if (vetoed(entry.id)) continue;          // retired by the caller
        float score = 0.0f;
        std::uint8_t lod = 0;
        float size_px = 0.0f;
        float distance_m = 0.0f;
        if (!evaluate(camera, entry.light, selection.cull_m, score, lod, size_px,
                      distance_m)) {
            continue;
        }
        Candidate candidate{};
        candidate.id = entry.id;
        candidate.score = score;
        candidate.lod = lod;
        candidate.size_px = size_px;
        candidate.distance_m = distance_m;
        candidate.x = entry.light.x;
        candidate.y = entry.light.y;
        candidate.z = entry.light.z;
        candidate.radius = entry.light.radius;
        candidate.intensity = entry.light.intensity;
        insert(candidate);
    }

    // 4. Apply the chosen set. The total budget includes fading slots, so an
    //    admission that does not fit is deferred and revalidated next frame.
    bool keep[kMaxPool]{};
    for (std::size_t i = 0; i < chosen_count_; ++i) {
        const Candidate& candidate = chosen_[i];
        if (Slot* slot = find(candidate.id)) {
            const std::size_t index = static_cast<std::size_t>(slot - slots_);
            keep[index] = true;
            slot->state = SlotState::Active;
            slot->lod = candidate.lod;
            slot->size_px = candidate.size_px;
            slot->distance_m = candidate.distance_m;
            slot->score = static_cast<float>(candidate.score);
            slot->x = candidate.x;
            slot->y = candidate.y;
            slot->z = candidate.z;
            slot->radius = candidate.radius;
            slot->intensity = candidate.intensity;
            continue;
        }
        if (used < config_.capacity) {
            if (Slot* fresh = acquire(candidate)) {
                ++used;
                keep[static_cast<std::size_t>(fresh - slots_)] = true;
                continue;
            }
        }
        // Recorded only; never admitted from this list.
        if (pending_count_ < kMaxPool) pending_ids_[pending_count_++] = candidate.id;
        ++deferred_;
    }

    // 5. Residents that lost their place fade out and keep holding budget.
    for (std::size_t i = 0; i < config_.capacity; ++i) {
        Slot& slot = slots_[i];
        if (slot.state != SlotState::Active || keep[i]) continue;
        slot.state = SlotState::Fading;
    }

    // 6. Simulation-time fade. dt = 0 is a pause: geometry updates, opacity does
    //    not move and no slot is freed.
    if (dt_s > 0.0) advance(dt_s);
    return true;
}

void DistantLightPool::advance(double dt_s) noexcept {
    for (std::size_t i = 0; i < config_.capacity; ++i) {
        Slot& slot = slots_[i];
        if (slot.state == SlotState::Free) continue;
        const bool leaving = slot.state != SlotState::Active;
        advance_fade(slot.opacity, leaving ? 0.0 : 1.0, dt_s, config_.fade, config_.policy);
        if (leaving && slot.opacity <= 0.0) {
            const std::uint32_t generation =
                slot.generation == std::numeric_limits<std::uint32_t>::max()
                    ? std::numeric_limits<std::uint32_t>::max()
                    : slot.generation + 1;
            slot = Slot{};
            slot.generation = generation; // stale handles stay stale
        }
    }
    active_ = 0;
    fading_ = 0;
    for (std::size_t i = 0; i < config_.capacity; ++i) {
        if (slots_[i].state == SlotState::Active) {
            ++active_;
        } else if (slots_[i].state != SlotState::Free) {
            ++fading_;
        }
    }
}

bool DistantLightPool::vetoed(std::uint32_t id) const noexcept {
    for (std::size_t i = 0; i < veto_count_; ++i) {
        if (veto_ids_[i] == id) return true;
    }
    return false;
}

bool DistantLightPool::resolve(LightHandle handle, SlotView& out) const noexcept {
    auto* self = const_cast<DistantLightPool*>(this);
    // Validate the wide value against both bounds before any narrowing use.
    if (handle.generation == 0 || handle.index >= static_cast<std::uint32_t>(kMaxPool)) {
        ++self->rejected_handles_;
        return false;
    }
    const std::size_t index = static_cast<std::size_t>(handle.index);
    if (!configured_ || index >= config_.capacity) {
        ++self->rejected_handles_;
        return false;
    }
    const Slot& slot = slots_[index];
    if (slot.state == SlotState::Free || slot.generation != handle.generation) {
        ++self->rejected_handles_;
        return false;
    }
    out.handle = handle;
    out.id = slot.id;
    out.state = slot.state;
    out.opacity = slot.opacity;
    out.lod = slot.lod;
    out.size_px = slot.size_px;
    out.distance_m = slot.distance_m;
    out.score = slot.score;
    return true;
}

bool DistantLightPool::retire(LightHandle handle) noexcept {
    SlotView view{};
    if (!resolve(handle, view)) return false;
    Slot& slot = slots_[static_cast<std::size_t>(handle.index)];
    if (slot.state == SlotState::Active || slot.state == SlotState::Fading) {
        slot.state = SlotState::Retired;
    }
    if (!vetoed(slot.id) && veto_count_ < kMaxPool) veto_ids_[veto_count_++] = slot.id;
    return true;
}

bool DistantLightPool::retireId(std::uint32_t id) noexcept {
    if (id == 0) return false;
    for (std::size_t i = 0; i < config_.capacity; ++i) {
        Slot& slot = slots_[i];
        if (slot.state == SlotState::Free || slot.id != id) continue;
        return retire(LightHandle{static_cast<std::uint32_t>(i), slot.generation});
    }
    return false;
}

} // namespace vcp

#pragma once

#include <cstddef>
#include <cstdint>

namespace vcp {

// LOD-003 — distant light system (stateful, portable, C++17).
//
// Decides which already-known lights are worth drawing, at what LOD and with
// which fade, across frames. All state lives in fixed-size buffers: no heap
// allocation, no sorting, bounded work per frame.
//
// Design continued from the LOD-002-R1 checkpoint:
//   * fixed total budget (active + fading/outgoing lights),
//   * deferred admission when the budget is full,
//   * stable identity across frames (caller-provided id),
//   * deduplication of equal ids within a frame,
//   * deterministic selection even when candidates exceed the budget,
//   * double-precision absolute clock,
//   * smoothstep distance fade,
//   * position/visibility invalidation (time-based fade out),
//   * bounded open-addressing hash with a probe cap,
//   * no per-frame allocations.
//
// Research reference only (no code copied): ThirteenAG/III.VC.SA.IV.Project2DFX,
// whose documented behavior is a separate distant-light simulation with
// distance/FOV fades. This module is an independent selector: it installs no
// hook, reads no game memory, creates no entities and is never called by the
// ASI.

struct DistantLight {
    std::uint32_t id{0};              // stable identity across frames
    float x{0.0f};
    float y{0.0f};
    float z{0.0f};
    // Corona radius in metres at the full-brightness distance.
    float radius{1.5f};
    // 0..1 authored brightness; the distance fade multiplies it.
    float intensity{1.0f};
    std::uint16_t model{0};
    std::uint16_t group{0};
};

struct DistantLightConfig {
    // No fade below this distance.
    float full_brightness_m{120.0f};
    // Not drawn beyond this distance.
    float cull_m{450.0f};
    // LOD thresholds; LOD 0 is the closest, LOD 2 the coarsest.
    float lod1_m{180.0f};
    float lod2_m{320.0f};
    // Horizontal half field of view, degrees.
    float horizontal_half_fov_deg{55.0f};
    // Corona size in pixels at full_brightness_m (1080p reference).
    float reference_corona_px{6.0f};
    // Sub-pixel coronas are dropped instead of drawn as flickering dots.
    float min_corona_px{1.0f};
    // Fill-rate cap: a corona never covers more than this many pixels.
    float max_corona_px{32.0f};
    // Fixed total budget: active + fading/outgoing lights never exceed this.
    std::uint16_t max_lights{64};
    // Time (seconds) a light takes to fade out once it loses eligibility.
    double fade_out_seconds{0.5};
};

struct DistantLightCamera {
    float px{0.0f};
    float py{0.0f};
    float pz{0.0f};
    // Normalized forward and right vectors.
    float fx{0.0f};
    float fy{0.0f};
    float fz{1.0f};
    float rx{1.0f};
    float ry{0.0f};
    float rz{0.0f};
};

struct DistantLightOutput {
    std::uint32_t id{0};              // stable identity of the light
    std::uint16_t index{0};           // input index of the light owning the slot
    std::uint8_t lod{0};              // 0, 1 or 2
    float alpha{0.0f};                // distance fade * intensity * fade-out, 0..1
    float size_px{0.0f};
    float distance_m{0.0f};
};

class DistantLightSystem {
public:
    static constexpr std::size_t kMaxLights = 256;
    static constexpr std::size_t kMaxProbes = 64;

    // Rejects non-finite or inconsistent settings instead of clamping them.
    bool configure(const DistantLightConfig& config) noexcept;
    const DistantLightConfig& config() const noexcept { return config_; }

    // Processes one frame. `now` is absolute time in seconds (double clock).
    // Writes at most out_capacity outputs and returns how many were written.
    // Deterministic: input order, no sorting, no allocation, bounded probes.
    std::size_t update(const DistantLightCamera& camera, double now,
                       const DistantLight* lights, std::size_t count,
                       DistantLightOutput* out, std::size_t out_capacity) noexcept;

    // Observability for tests and diagnostics.
    std::uint64_t considered() const noexcept { return considered_; }
    std::uint64_t eligible() const noexcept { return eligible_; }
    std::uint64_t admitted() const noexcept { return admitted_; }
    std::uint64_t deferred() const noexcept { return deferred_; }
    std::uint64_t duplicates() const noexcept { return duplicates_; }
    std::uint64_t culled_distance() const noexcept { return culled_distance_; }
    std::uint64_t culled_frustum() const noexcept { return culled_frustum_; }
    std::uint64_t culled_invalid() const noexcept { return culled_invalid_; }
    std::uint64_t faded_out() const noexcept { return faded_out_; }
    std::uint64_t hash_probes() const noexcept { return hash_probes_; }
    std::uint64_t hash_probe_overflow() const noexcept { return hash_probe_overflow_; }
    std::size_t slotCount() const noexcept { return slot_count_; }
    std::size_t maxLights() const noexcept { return config_.max_lights; }
    void resetCounters() noexcept;

private:
    DistantLightConfig config_{};
    bool configured_{false};

    struct Slot {
        std::uint32_t id{0};
        std::uint16_t index{0};       // input index that last refreshed the slot
        bool occupied{false};
        bool fading_out{false};
        double fade_start{0.0};       // absolute time when fade-out began
        double last_seen{0.0};
        float distance_m{0.0f};
        DistantLight light{};
    };

    struct HashEntry {
        std::uint32_t id{0};
        std::int32_t slot{-1};        // -1 == empty
    };

    static constexpr std::size_t kHashCapacity = 512; // 2 * kMaxLights, load <= 0.5

    Slot slots_[kMaxLights]{};
    std::size_t slot_count_{0};
    HashEntry hash_[kHashCapacity]{};

    std::uint64_t considered_{0};
    std::uint64_t eligible_{0};
    std::uint64_t admitted_{0};
    std::uint64_t deferred_{0};
    std::uint64_t duplicates_{0};
    std::uint64_t culled_distance_{0};
    std::uint64_t culled_frustum_{0};
    std::uint64_t culled_invalid_{0};
    std::uint64_t faded_out_{0};
    std::uint64_t hash_probes_{0};
    std::uint64_t hash_probe_overflow_{0};

    void clearHash() noexcept;
    std::int32_t findSlot(std::uint32_t id) noexcept;
    void insertHash(std::uint32_t id, std::int32_t slot) noexcept;
    std::int32_t findEmptySlot() noexcept;
    void freeSlot(std::size_t slot) noexcept;

    bool validLight(const DistantLight& light) noexcept;
    float distanceAlpha(float distance) const noexcept;
    float fadeOutMultiplier(const Slot& slot, double now) const noexcept;
    std::uint8_t lodFor(float distance) const noexcept;
    float sizePx(float distance, float radius) const noexcept;
};

} // namespace vcp

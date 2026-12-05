#pragma once

#include <cstddef>
#include <cstdint>

namespace vcp {

// RENDER-001 — distant lights and LOD selection (Project2DFX scope).
//
// Research reference only (no code copied): ThirteenAG/III.VC.SA.IV.Project2DFX
// @ 0d16c6bb155f4a5fee55f9e82d03c9f343db2324, whose documented behavior is a
// separate distant-light simulation plus distance/FOV fades, with the distance
// knobs separated from the engine draw distance. This module is an independent
// selector: it decides which already-known lights are worth drawing, at what
// LOD and with which fade. It installs no hook, reads no game memory, creates no
// entities and is never called by the ASI.
//
// Cost model: squared distances only, no square root for culled lights, no
// allocation and no sorting. All state lives in the caller's buffers.

struct DistantLight {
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
    // Hard budget; the selector never writes more, even if more are visible.
    std::uint16_t max_lights{64};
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
    std::uint16_t index{0};     // index in the caller's input array
    std::uint8_t lod{0};        // 0, 1 or 2
    float alpha{0.0f};          // distance fade * intensity, 0..1
    float size_px{0.0f};
    float distance_m{0.0f};
};

class DistantLightSelector {
public:
    static constexpr std::size_t kMaxLights = 256;

    // Rejects non-finite or inconsistent settings instead of clamping them.
    bool configure(const DistantLightConfig& config) noexcept;
    const DistantLightConfig& config() const noexcept { return config_; }

    // Fills `out` with at most config().max_lights visible lights and returns
    // how many were written. Returns 0 for invalid arguments, a full output
    // buffer or an unconfigured selector. The output is deterministic: input
    // order, no sorting, no reallocation.
    std::size_t select(const DistantLightCamera& camera, const DistantLight* lights,
                       std::size_t count, DistantLightOutput* out,
                       std::size_t out_capacity) noexcept;

    // Observability for tests and diagnostics. Squared distances are computed
    // once per input light; square roots only for lights that survive culling.
    std::uint64_t considered() const noexcept { return considered_; }
    std::uint64_t culled_distance() const noexcept { return culled_distance_; }
    std::uint64_t culled_frustum() const noexcept { return culled_frustum_; }
    std::uint64_t culled_subpixel() const noexcept { return culled_subpixel_; }
    std::uint64_t dropped_budget() const noexcept { return dropped_budget_; }
    std::uint64_t squareRoots() const noexcept { return square_roots_; }
    void resetCounters() noexcept;

private:
    DistantLightConfig config_{};
    bool configured_{false};
    std::uint64_t considered_{0};
    std::uint64_t culled_distance_{0};
    std::uint64_t culled_frustum_{0};
    std::uint64_t culled_subpixel_{0};
    std::uint64_t dropped_budget_{0};
    std::uint64_t square_roots_{0};
};

} // namespace vcp

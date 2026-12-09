#pragma once

#include <cstddef>
#include <cstdint>

#include "vcp/distant_lights.hpp"

namespace vcp {

// RENDER-001B / CORE-042 — persistent distant-light pool on top of
// DistantLightSelector. The selector stays untouched, so the 388 RENDER-001
// checks keep their API and their meaning. This module only adds state that the
// stateless selector cannot hold: stable slots, generations, time-based fade,
// hysteresis and deferred admission.
//
// It installs no hook, reads no game memory, creates no entity and is not called
// by the ASI. It reuses Project2DFX's documented behaviour only; no code is
// copied (upstream is GPL-3.0, see docs/FREEBUFF-CORE-042.md).

// One caller-supplied identity plus the geometry the selector already knows.
// `id` must be non-zero and stable for the same physical light.
struct IdentifiedLight {
    std::uint32_t id{0};
    DistantLight light{};
};

// Fade driven by simulation time only. Wall clock is never read here.
enum class FadePolicy : std::uint8_t {
    // A step longer than max_dt_s is shortened to max_dt_s and applied.
    Clamp = 0,
    // A step longer than max_dt_s is refused: opacity does not move.
    Discard,
};

struct FadeParams {
    // Upper bound for one simulation step, in seconds. Must be finite and > 0.
    double max_dt_s{0.25};
    // Full transition times, in seconds. Both finite and > 0.
    double fade_in_s{0.20};
    double fade_out_s{0.35};
};

// Advances `opacity` towards `target` (0 or 1) by simulation time.
//
// Returns false and leaves `opacity` untouched when the step is unusable:
// NaN, infinite, zero (pause), negative (clock went backwards), a target that is
// not exactly 0 or 1, invalid parameters, or a step above max_dt_s under
// FadePolicy::Discard. A refused step is never a silent jump to the target.
//
// Deterministic and allocation free. `opacity` is sanitized into [0,1] in place.
bool advance_fade(double& opacity, double target, double dt_s, const FadeParams& params,
                  FadePolicy policy) noexcept;

bool valid_fade_params(const FadeParams& params) noexcept;

enum class SlotState : std::uint8_t {
    Free = 0,
    // Chosen this frame: target opacity 1.
    Active,
    // Not chosen: target opacity 0, still occupies the fixed budget.
    Fading,
    // Opacity reached 0. Transient: the next update frees the slot.
    Retired,
};

// Opaque handle: index plus the slot generation. Never dereference without
// resolve(). A handle from another pool identity, a reset or a reused slot is
// rejected.
struct LightHandle {
    std::uint32_t index{0xFFFFFFFFu};
    std::uint32_t generation{0};
};

constexpr LightHandle kInvalidHandle{};

struct SlotView {
    LightHandle handle{};
    std::uint32_t id{0};
    SlotState state{SlotState::Free};
    double opacity{0.0};
    std::uint8_t lod{0};
    float size_px{0.0f};
    float distance_m{0.0f};
    float score{0.0f};
};

struct PoolConfig {
    // Fixed capacity, 1..kMaxPool. Total budget includes Fading slots.
    std::size_t capacity{64};
    // DistantLightConfig is validated by the inner selector.
    DistantLightConfig selection{};
    // A resident stays eligible up to cull_m * resident_margin (hysteresis).
    double resident_margin{1.10};
    // A challenger must beat a resident by this score margin to displace it.
    double replace_bonus{0.05};
    FadeParams fade{};
    FadePolicy policy{FadePolicy::Clamp};
};

class DistantLightPool {
public:
    static constexpr std::size_t kMaxPool = 256;

    bool configure(const PoolConfig& config) noexcept;
    const PoolConfig& config() const noexcept { return config_; }
    bool configured() const noexcept { return configured_; }

    // One frame. `dt_s` is simulation time since the previous call. Returns
    // false for an unusable configuration or arguments; state is then untouched.
    bool update(double dt_s, const DistantLightCamera& camera, const IdentifiedLight* lights,
                std::size_t count) noexcept;

    // Identity of this pool instance. A reset bumps it, so old handles fail.
    std::uint32_t poolIdentity() const noexcept { return pool_identity_; }
    void reset() noexcept;

    std::size_t capacity() const noexcept { return config_.capacity; }
    std::size_t activeCount() const noexcept { return active_; }
    std::size_t fadingCount() const noexcept { return fading_; }
    // Slots in Active or Fading state: what the fixed budget currently holds.
    std::size_t usedCount() const noexcept { return active_ + fading_; }

    bool resolve(LightHandle handle, SlotView& out) const noexcept;

    // Explicit safe retirement: keeps the slot until opacity reaches 0.
    bool retire(LightHandle handle) noexcept;
    bool retireId(std::uint32_t id) noexcept;

    // Work accounting, for tests and diagnostics.
    std::uint64_t examined() const noexcept { return examined_; }
    std::uint64_t slotProbes() const noexcept { return probes_; }
    std::uint64_t deferred() const noexcept { return deferred_; }
    std::uint64_t rejectedHandles() const noexcept { return rejected_handles_; }

private:
    struct Slot {
        std::uint32_t generation{0};
        std::uint32_t id{0};
        SlotState state{SlotState::Free};
        double opacity{0.0};
        std::uint8_t lod{0};
        std::uint16_t model{0};
        std::uint16_t group{0};
        // Snapshot geometry: a resident light keeps fading even when it stops
        // appearing in the caller's input for a frame.
        float x{0.0f};
        float y{0.0f};
        float z{0.0f};
        float radius{0.0f};
        float intensity{0.0f};
        float size_px{0.0f};
        float distance_m{0.0f};
        float score{0.0f};
    };

    struct Candidate {
        std::uint32_t id{0};
        bool resident{false};
        double score{0.0};
        std::uint8_t lod{0};
        float size_px{0.0f};
        float distance_m{0.0f};
        // Geometry snapshot, so an admitted slot can be re-evaluated next frame.
        float x{0.0f};
        float y{0.0f};
        float z{0.0f};
        float radius{0.0f};
        float intensity{0.0f};
    };

    // Fixed open-addressing index, rebuilt once per frame: id -> slot. Bounded,
    // allocation free, and it keeps the per-candidate lookup O(1) instead of a
    // scan over the whole pool.
    struct IndexEntry {
        std::uint32_t id{0};
        std::uint32_t slot{0}; // 0 = empty, otherwise slot index + 1
    };
    static constexpr std::size_t kIndexSize = 512;

    void rebuildIndex() noexcept;
    Slot* find(std::uint32_t id) noexcept;
    const Slot* find(std::uint32_t id) const noexcept;
    Slot* findLinear(std::uint32_t id) noexcept;
    static bool better(const Candidate& a, const Candidate& b) noexcept;
    Slot* acquire(const Candidate& candidate) noexcept;
    bool insert(Candidate candidate) noexcept;
    bool eligibleResident(const Slot& slot, const DistantLightCamera& camera) const noexcept;
    bool evaluate(const DistantLightCamera& camera, const DistantLight& light, float cull_m,
                  float& score, std::uint8_t& lod, float& size_px,
                  float& distance_m) const noexcept;
    void advance(double dt_s) noexcept;

    PoolConfig config_{};
    bool configured_{false};
    std::uint32_t pool_identity_{1};

    Slot slots_[kMaxPool]{};
    IndexEntry index_[kIndexSize]{};
    // Chosen set for this frame, sorted by (score desc, id asc).
    Candidate chosen_[kMaxPool]{};
    std::size_t chosen_count_{0};
    // Ids refused this frame for lack of budget; never admitted from here, only
    // recorded so the next frame revalidates them.
    std::uint32_t pending_ids_[kMaxPool]{};
    std::size_t pending_count_{0};
    // Retired identities. While the caller keeps offering the light, the pool
    // must not re-admit it. The veto lifts only when the light stops being
    // offered, so the caller keeps control of its own retirement.
    std::uint32_t veto_ids_[kMaxPool]{};
    std::size_t veto_count_{0};
    bool vetoed(std::uint32_t id) const noexcept;

    DistantLightSelector selector_{};
    float tan_half_{1.0f};
    float cull_sq_{0.0f};
    std::size_t active_{0};
    std::size_t fading_{0};
    std::uint64_t examined_{0};
    std::uint64_t probes_{0};
    std::uint64_t deferred_{0};
    std::uint64_t rejected_handles_{0};
};

} // namespace vcp

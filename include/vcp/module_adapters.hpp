#pragma once

#include <cstdint>

#include "vcp/capacity_limit.hpp"
#include "vcp/config.hpp"
#include "vcp/frame_rate_correction.hpp"
#include "vcp/game_timer.hpp"
#include "vcp/streaming_budget.hpp"

namespace vcp {

// CORE-028 — adapters for FPS-001, FIX-001, MEM-001 and LIMIT-001.
//
// An adapter is a portable entry point, not a hook. It computes only when its
// module is Active AND a signature profile is accredited; otherwise it is inert.
// No address, signature or RwRenderState mapping is defined here, so an adapter
// cannot patch the game even when configured as Active.

struct SignatureAccreditation {
    bool accredited{false};
    // Must be non-zero: a profile without an identity is not an accreditation.
    std::uint32_t profile_id{0};
};

enum class AdapterState : std::uint8_t {
    Disabled = 0,
    // Requested Active/Diagnostic but not accredited: no computation at all.
    Blocked,
    // Diagnostic with accreditation: observable but never mutates.
    Prepared,
    // Active with accreditation: computes values for a future native adapter.
    Active,
};

struct AdapterStatus {
    AdapterState state{AdapterState::Disabled};
    // Always false in this build: the portable layer installs no hook.
    bool hooks_installed{false};
};

class ModuleAdapters {
public:
    void configure(const Config& config, SignatureAccreditation accreditation) noexcept;

    AdapterStatus frameRate() const noexcept { return frame_rate_; }
    AdapterStatus gameTimer() const noexcept { return timer_; }
    AdapterStatus streaming() const noexcept { return streaming_; }
    AdapterStatus limits() const noexcept { return limits_; }

    // Portable entry points. Inert unless the corresponding state is Active.
    FrameRateScale frameRateScale(double time_step) noexcept;
    bool advanceClock(double frame_ms) noexcept;
    const GameClock& clock() const noexcept { return clock_; }

    StreamingBudget budget() const noexcept;
    CapacityStatus expandLimit(CapacityAllocator allocator, void* context) noexcept;

    const Config& config() const noexcept { return config_; }
    SignatureAccreditation accreditation() const noexcept { return accreditation_; }

private:
    static AdapterState decide(ModuleMode mode,
                               const SignatureAccreditation& accreditation) noexcept;
    static bool accreditationValid(const SignatureAccreditation& accreditation) noexcept;

    Config config_{};
    SignatureAccreditation accreditation_{};
    AdapterStatus frame_rate_{};
    AdapterStatus timer_{};
    AdapterStatus streaming_{};
    AdapterStatus limits_{};
    GameClock clock_{};
    CapacityLimit limit_{};
    bool limit_configured_{false};
};

} // namespace vcp

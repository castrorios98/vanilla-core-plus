#pragma once

#include <cstdint>

#include "vcp/pool_expansion.hpp"

namespace vcp::sa {

// Verified metadata for GTA SA (US 1.0) PtrNodeDoubleLink pool.
// Sources (evidence, cited; no addresses used by runtime code here):
// - gta-reversed source/game_sa/Pools.cpp: ms_pPtrNodeDoubleLinkPool = new CPtrNodeDoubleLinkPool(3200, "PtrNode Double");
//   and ms_pPtrNodeDoubleLinkPool at 0xB74488.
// - plugin-sdk plugin_sa/game_sa/CPools.h/.cpp: ms_pPtrNodeDoubleLinkPool at 0xB74488.
// - plugin-sdk plugin_sa/game_sa/CPtrNodeDoubleLink.h: sizeof(CPtrNodeDoubleLink) == 0xC (pItem,pNext,pPrev).
// - Open Limit Adjuster docs (GTAMods wiki / III.VC.SA.LimitAdjuster): PtrNode Doubles default 3200.
// Activation is disabled: this adapter only builds a portable transaction request.

struct PtrNodeDoubleLinkPoolInfo {
    static constexpr std::uint32_t kPoolId = 0x504E4444u; // 'PNDD' stable local id
    static constexpr std::uint64_t kOriginalCapacity = 3200; // elements
    static constexpr std::uint64_t kElementSizeBytes = 12;  // sizeof(CPtrNodeDoubleLink)
    static constexpr std::uint64_t kDefaultAlignment = 4;    // pointer-sized alignment policy
    // Evidence-only address (NOT used for patching here): CPools::ms_pPtrNodeDoubleLinkPool = 0xB74488.
    static constexpr std::uint32_t kPoolPtrGlobalAddressEvidence = 0x00B74488u;
};

struct PtrNodeDoubleLinkAdapterConfig {
    bool enabled = false; // MUST remain false until protocol gates + explicit owner authorization.
    std::uint64_t requested_capacity = PtrNodeDoubleLinkPoolInfo::kOriginalCapacity;
    std::uint64_t memory_budget_bytes = 0;
    std::uint64_t max_index_policy = 0x7fffffffULL; // conservative policy cap, not universal x86 limit
};

enum class PtrNodeDoubleLinkAdapterStatus : std::uint8_t {
    Ok = 0,
    Disabled,
    InvalidConfig,
};

struct PtrNodeDoubleLinkAdapterPlan {
    PtrNodeDoubleLinkAdapterStatus status = PtrNodeDoubleLinkAdapterStatus::Disabled;
    PoolExpansionRequest request{};
};

// Builds a portable PoolExpansionRequest. Does NOT touch game memory, does NOT
// compute native patches, does NOT enable any hook.
PtrNodeDoubleLinkAdapterPlan buildPtrNodeDoubleLinkPlan(
    const PtrNodeDoubleLinkAdapterConfig& config) noexcept;

} // namespace vcp::sa

#pragma once

#include <cstdint>

namespace vcp {

// MEM-001 — configurable memory and streaming budget.
//
// Independent model built from the published purpose of MixSets and Proper
// Streaming (avoid 32-bit address-space exhaustion and streaming stalls). No
// upstream code, no game address, no allocation and no hook. The ASI entry
// point never calls it.
//
// The reference target is a modest machine with HDD storage: the streaming
// share is capped by physical memory minus the OS reserve, never by pagefile
// overcommit, so the budget cannot describe a working set that would thrash.

inline constexpr std::uint64_t kMebibyte = 1024ull * 1024ull;

enum class BudgetStatus : std::uint8_t {
    Ok = 0,
    InvalidTotal,
    InvalidReserve,
    InvalidAddressSpace,
    InvalidShare,
    InvalidMinimum,
    InsufficientUsable,
    StreamingTooLarge,
    ArithmeticOverflow,
};

struct StreamingBudgetConfig {
    // Physical memory the game may assume, in MiB.
    std::uint64_t installed_ram_mib{2048};
    // OS, drivers and non-streaming game data.
    std::uint64_t reserved_mib{768};
    // 32-bit user address space: 2048 standard, 3072 with LAA.
    std::uint64_t address_space_mib{2048};
    std::uint32_t streaming_share_percent{60};
    std::uint64_t minimum_streaming_mib{96};
};

struct StreamingBudget {
    BudgetStatus status{BudgetStatus::InvalidTotal};
    // min(installed RAM, address space) minus the reserve.
    std::uint64_t usable_mib{0};
    std::uint64_t streaming_mib{0};
    std::uint64_t resident_mib{0};
    std::uint64_t streaming_bytes{0};

    bool ok() const noexcept { return status == BudgetStatus::Ok; }
};

// Validates the whole configuration before computing anything. On any error the
// result is all-zero with the specific status; no field is partially filled.
StreamingBudget planStreamingBudget(const StreamingBudgetConfig& config) noexcept;

// Checked unit conversions. Both return false instead of overflowing.
bool mibToBytes(std::uint64_t mib, std::uint64_t& bytes) noexcept;
bool bytesToMib(std::uint64_t bytes, std::uint64_t& mib) noexcept;

const char* budgetStatusMessage(BudgetStatus status) noexcept;

} // namespace vcp

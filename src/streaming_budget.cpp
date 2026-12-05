#include "vcp/streaming_budget.hpp"

#include <limits>

namespace vcp {
namespace {

// Supported target envelope for GTA SA 1.0 US x86. Values outside are rejected
// rather than clamped: a mistaken unit (bytes vs MiB) must not produce a
// confident but absurd budget.
constexpr std::uint64_t kMinimumInstalledMib = 512;
constexpr std::uint64_t kMaximumInstalledMib = 16384;
constexpr std::uint64_t kMinimumReserveMib = 128;
constexpr std::uint64_t kMinimumAddressSpaceMib = 1024;
constexpr std::uint64_t kMaximumAddressSpaceMib = 3072;
constexpr std::uint32_t kMinimumSharePercent = 10;
constexpr std::uint32_t kMaximumSharePercent = 80;
constexpr std::uint64_t kMinimumMinimumMib = 64;
constexpr std::uint64_t kMaximumMinimumMib = 1024;
// Publicly documented MixSets guidance: StreamMemory is expressed in MB, ranges
// up to 2048, and values above 1024 should not be used without LargeAddress.
constexpr std::uint64_t kMaximumStreamingMib = 2048;
constexpr std::uint64_t kStreamingWithoutLargeAddressMib = 1024;
constexpr std::uint64_t kLargeAddressSpaceMib = 3072;

StreamingBudget rejected(BudgetStatus status) noexcept {
    StreamingBudget budget{};
    budget.status = status;
    return budget;
}

} // namespace

bool mibToBytes(std::uint64_t mib, std::uint64_t& bytes) noexcept {
    if (mib > std::numeric_limits<std::uint64_t>::max() / kMebibyte) {
        return false;
    }
    bytes = mib * kMebibyte;
    return true;
}

bool bytesToMib(std::uint64_t bytes, std::uint64_t& mib) noexcept {
    mib = bytes / kMebibyte;
    return true;
}

StreamingBudget planStreamingBudget(const StreamingBudgetConfig& config) noexcept {
    if (config.installed_ram_mib < kMinimumInstalledMib ||
        config.installed_ram_mib > kMaximumInstalledMib) {
        return rejected(BudgetStatus::InvalidTotal);
    }
    if (config.reserved_mib < kMinimumReserveMib ||
        config.reserved_mib >= config.installed_ram_mib) {
        return rejected(BudgetStatus::InvalidReserve);
    }
    if (config.address_space_mib < kMinimumAddressSpaceMib ||
        config.address_space_mib > kMaximumAddressSpaceMib) {
        return rejected(BudgetStatus::InvalidAddressSpace);
    }
    if (config.streaming_share_percent < kMinimumSharePercent ||
        config.streaming_share_percent > kMaximumSharePercent) {
        return rejected(BudgetStatus::InvalidShare);
    }
    if (config.minimum_streaming_mib < kMinimumMinimumMib ||
        config.minimum_streaming_mib > kMaximumMinimumMib) {
        return rejected(BudgetStatus::InvalidMinimum);
    }

    const std::uint64_t physical = config.installed_ram_mib < config.address_space_mib
                                       ? config.installed_ram_mib
                                       : config.address_space_mib;
    const std::uint64_t usable = physical - config.reserved_mib;
    if (usable < config.minimum_streaming_mib) {
        return rejected(BudgetStatus::InsufficientUsable);
    }

    if (usable > std::numeric_limits<std::uint64_t>::max() /
                     config.streaming_share_percent) {
        return rejected(BudgetStatus::ArithmeticOverflow);
    }
    const std::uint64_t streaming =
        (usable * config.streaming_share_percent) / 100u;
    if (streaming < config.minimum_streaming_mib) {
        return rejected(BudgetStatus::InsufficientUsable);
    }
    if (streaming > kMaximumStreamingMib) {
        return rejected(BudgetStatus::StreamingTooLarge);
    }
    if (config.address_space_mib < kLargeAddressSpaceMib &&
        streaming > kStreamingWithoutLargeAddressMib) {
        return rejected(BudgetStatus::StreamingTooLarge);
    }

    std::uint64_t streaming_bytes = 0;
    if (!mibToBytes(streaming, streaming_bytes)) {
        return rejected(BudgetStatus::ArithmeticOverflow);
    }

    StreamingBudget budget{};
    budget.status = BudgetStatus::Ok;
    budget.usable_mib = usable;
    budget.streaming_mib = streaming;
    budget.resident_mib = usable - streaming;
    budget.streaming_bytes = streaming_bytes;
    return budget;
}

const char* budgetStatusMessage(BudgetStatus status) noexcept {
    switch (status) {
    case BudgetStatus::Ok: return "budget is valid";
    case BudgetStatus::InvalidTotal: return "installed memory is outside the supported range";
    case BudgetStatus::InvalidReserve: return "reserved memory is invalid for the installed total";
    case BudgetStatus::InvalidAddressSpace: return "address space is outside the 32-bit range";
    case BudgetStatus::InvalidShare: return "streaming share is outside the supported range";
    case BudgetStatus::InvalidMinimum: return "minimum streaming reserve is outside the supported range";
    case BudgetStatus::InsufficientUsable: return "usable memory cannot cover the streaming minimum";
    case BudgetStatus::StreamingTooLarge:
        return "streaming budget exceeds 2048 MiB or 1024 MiB without LargeAddress";
    case BudgetStatus::ArithmeticOverflow: return "budget arithmetic would overflow";
    }
    return "budget status is unknown";
}

} // namespace vcp

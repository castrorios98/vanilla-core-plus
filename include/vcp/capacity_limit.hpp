#pragma once

#include <cstdint>

namespace vcp {

// LIMIT-001 — one verifiable, reversible capacity change.
//
// Open Limit Adjuster changes fixed engine pool capacities. This module models a
// single capacity change independently: element size, checked byte size,
// caller-supplied allocation and an exact revert. It contains no game address,
// no pool constant, no hook and no upstream code, and the ASI never calls it.
//
// A concrete engine pool can only be bound once its original capacity and
// element size are verified in the authorized 1.0 US executable. Until then the
// mechanism is exercised with synthetic pools.

enum class CapacityStatus : std::uint8_t {
    Ok = 0,
    NotConfigured,
    InvalidOriginal,
    InvalidElementSize,
    InvalidRequested,
    ArithmeticOverflow,
    // The caller's allocator refused, or the request does not fit in the
    // available bytes. The previous capacity is preserved in both cases.
    AllocationFailed,
};

// Returns true when `bytes` were reserved. The tests use a synthetic allocator;
// nothing here allocates on its own.
using CapacityAllocator = bool (*)(std::uint64_t bytes, void* context) noexcept;

class CapacityLimit {
public:
    // original_capacity and element_size_bytes must both be non-zero and their
    // product must not overflow.
    bool configure(std::uint64_t original_capacity,
                   std::uint32_t element_size_bytes) noexcept;

    // Requests a capacity >= the original. Validates, checks available_bytes and
    // only then calls the allocator. On any failure the limit keeps its previous
    // capacity, so a failed expansion never leaves a partial state.
    CapacityStatus expand(std::uint64_t requested_capacity,
                          std::uint64_t available_bytes,
                          CapacityAllocator allocator, void* context) noexcept;

    // Restores the original capacity. Idempotent and safe before any expansion.
    CapacityStatus revert() noexcept;

    std::uint64_t originalCapacity() const noexcept { return original_; }
    std::uint64_t capacity() const noexcept { return capacity_; }
    std::uint64_t allocatedBytes() const noexcept { return allocated_bytes_; }
    std::uint32_t elementSize() const noexcept { return element_size_; }
    bool expanded() const noexcept { return expanded_; }
    bool configured() const noexcept { return configured_; }

private:
    std::uint64_t original_{0};
    std::uint64_t capacity_{0};
    std::uint64_t allocated_bytes_{0};
    std::uint32_t element_size_{0};
    bool configured_{false};
    bool expanded_{false};
};

} // namespace vcp

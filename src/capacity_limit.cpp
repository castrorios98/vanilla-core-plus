#include "vcp/capacity_limit.hpp"

#include <limits>

namespace vcp {
namespace {

bool byteSize(std::uint64_t capacity, std::uint32_t element_size,
              std::uint64_t& bytes) noexcept {
    if (element_size == 0) {
        return false;
    }
    if (capacity > std::numeric_limits<std::uint64_t>::max() / element_size) {
        return false;
    }
    bytes = capacity * element_size;
    return true;
}

} // namespace

bool CapacityLimit::configure(std::uint64_t original_capacity,
                              std::uint32_t element_size_bytes) noexcept {
    std::uint64_t bytes = 0;
    if (original_capacity == 0 ||
        !byteSize(original_capacity, element_size_bytes, bytes)) {
        return false;
    }
    original_ = original_capacity;
    capacity_ = original_capacity;
    allocated_bytes_ = bytes;
    element_size_ = element_size_bytes;
    configured_ = true;
    expanded_ = false;
    return true;
}

CapacityStatus CapacityLimit::expand(std::uint64_t requested_capacity,
                                    std::uint64_t available_bytes,
                                    CapacityAllocator allocator,
                                    void* context) noexcept {
    if (!configured_) {
        return CapacityStatus::NotConfigured;
    }
    if (requested_capacity < original_) {
        return CapacityStatus::InvalidRequested;
    }

    // Keeping the original capacity is already a valid, reversible state.
    if (requested_capacity == original_) {
        std::uint64_t bytes = 0;
        if (!byteSize(original_, element_size_, bytes)) {
            return CapacityStatus::ArithmeticOverflow;
        }
        capacity_ = original_;
        allocated_bytes_ = bytes;
        expanded_ = false;
        return CapacityStatus::Ok;
    }

    std::uint64_t bytes = 0;
    if (!byteSize(requested_capacity, element_size_, bytes)) {
        return CapacityStatus::ArithmeticOverflow;
    }
    if (allocator == nullptr || bytes > available_bytes) {
        return CapacityStatus::AllocationFailed;
    }
    if (!allocator(bytes, context)) {
        return CapacityStatus::AllocationFailed;
    }

    capacity_ = requested_capacity;
    allocated_bytes_ = bytes;
    expanded_ = true;
    return CapacityStatus::Ok;
}

CapacityStatus CapacityLimit::revert() noexcept {
    if (!configured_) {
        return CapacityStatus::NotConfigured;
    }
    std::uint64_t bytes = 0;
    if (!byteSize(original_, element_size_, bytes)) {
        return CapacityStatus::ArithmeticOverflow;
    }
    capacity_ = original_;
    allocated_bytes_ = bytes;
    expanded_ = false;
    return CapacityStatus::Ok;
}

} // namespace vcp

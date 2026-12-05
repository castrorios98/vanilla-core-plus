// LIMIT-001 — reversible capacity limit tests.
//
// Portable and deterministic: synthetic pools and a synthetic allocator. No game
// memory, no hook, no ASI. Checks stay active under NDEBUG; the harness proves it.

#include "vcp/capacity_limit.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {

int g_checks = 0;
int g_failures = 0;
int g_suite_failures = 0;

#define VCP_CK(expression)                                                     \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(expression)) {                                                   \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": "      \
                      << #expression << '\n';                                  \
            ++g_failures;                                                      \
            ++g_suite_failures;                                                \
        }                                                                      \
    } while (false)

bool harnessCountsFalseCondition() {
    int local_failures = 0;
#define LOCAL_CK(expression)                                                   \
    do {                                                                       \
        if (!(expression)) {                                                   \
            ++local_failures;                                                  \
        }                                                                      \
    } while (false)
    LOCAL_CK(false);
#undef LOCAL_CK
    return local_failures == 1;
}

// Synthetic pool: 50 000 elements of 16 bytes = 800 000 bytes.
constexpr std::uint64_t kOriginal = 50000;
constexpr std::uint32_t kElement = 16;
constexpr std::uint64_t kOriginalBytes = kOriginal * kElement;

struct AllocatorLog {
    int calls{0};
    std::uint64_t last_bytes{0};
    bool result{true};
};

bool recordingAllocator(std::uint64_t bytes, void* context) noexcept {
    auto* log = static_cast<AllocatorLog*>(context);
    ++log->calls;
    log->last_bytes = bytes;
    return log->result;
}

void suiteL01OriginalCapacity() {
    vcp::CapacityLimit limit;
    VCP_CK(!limit.configured());
    VCP_CK(limit.configure(kOriginal, kElement));
    VCP_CK(limit.configured());
    VCP_CK(limit.originalCapacity() == kOriginal);
    VCP_CK(limit.capacity() == kOriginal);
    VCP_CK(limit.allocatedBytes() == kOriginalBytes);
    VCP_CK(limit.elementSize() == kElement);
    VCP_CK(!limit.expanded());
}

void suiteL02ExpandedCapacity() {
    vcp::CapacityLimit limit;
    VCP_CK(limit.configure(kOriginal, kElement));
    AllocatorLog log;
    const auto status = limit.expand(100000, 1600000, recordingAllocator, &log);
    VCP_CK(status == vcp::CapacityStatus::Ok);
    VCP_CK(limit.capacity() == 100000);
    VCP_CK(limit.allocatedBytes() == 1600000);
    VCP_CK(limit.expanded());
    VCP_CK(log.calls == 1);
    VCP_CK(log.last_bytes == 1600000);
}

void suiteL03SameCapacitySkipsAllocation() {
    vcp::CapacityLimit limit;
    VCP_CK(limit.configure(kOriginal, kElement));
    AllocatorLog log;
    const auto status = limit.expand(kOriginal, kOriginalBytes, recordingAllocator, &log);
    VCP_CK(status == vcp::CapacityStatus::Ok);
    VCP_CK(log.calls == 0); // no allocation is needed to stay at the original
    VCP_CK(limit.capacity() == kOriginal);
    VCP_CK(limit.allocatedBytes() == kOriginalBytes);
    VCP_CK(!limit.expanded());
}

void suiteL04AllocationFailureKeepsState() {
    vcp::CapacityLimit limit;
    VCP_CK(limit.configure(kOriginal, kElement));
    AllocatorLog log;
    log.result = false;
    const auto status = limit.expand(200000, 4000000, recordingAllocator, &log);
    VCP_CK(status == vcp::CapacityStatus::AllocationFailed);
    VCP_CK(log.calls == 1);
    VCP_CK(limit.capacity() == kOriginal);
    VCP_CK(limit.allocatedBytes() == kOriginalBytes);
    VCP_CK(!limit.expanded());
}

void suiteL05InsufficientAvailable() {
    vcp::CapacityLimit limit;
    VCP_CK(limit.configure(kOriginal, kElement));
    AllocatorLog log;
    const auto status = limit.expand(100000, 1599999, recordingAllocator, &log);
    VCP_CK(status == vcp::CapacityStatus::AllocationFailed);
    VCP_CK(log.calls == 0); // rejected before touching the allocator
    VCP_CK(limit.capacity() == kOriginal);
    VCP_CK(!limit.expanded());

    // Exactly the required bytes is enough.
    const auto exact = limit.expand(100000, 1600000, recordingAllocator, &log);
    VCP_CK(exact == vcp::CapacityStatus::Ok);
    VCP_CK(limit.capacity() == 100000);
}

void suiteL06ArithmeticOverflow() {
    vcp::CapacityLimit limit;
    VCP_CK(limit.configure(kOriginal, kElement));
    AllocatorLog log;
    const auto status = limit.expand(std::numeric_limits<std::uint64_t>::max(),
                                     std::numeric_limits<std::uint64_t>::max(),
                                     recordingAllocator, &log);
    VCP_CK(status == vcp::CapacityStatus::ArithmeticOverflow);
    VCP_CK(log.calls == 0);
    VCP_CK(limit.capacity() == kOriginal);
    VCP_CK(!limit.expanded());
}

void suiteL07ShrinkRejected() {
    vcp::CapacityLimit limit;
    VCP_CK(limit.configure(kOriginal, kElement));
    AllocatorLog log;
    const auto status = limit.expand(kOriginal - 1, 8000000, recordingAllocator, &log);
    VCP_CK(status == vcp::CapacityStatus::InvalidRequested);
    VCP_CK(log.calls == 0);
    VCP_CK(limit.capacity() == kOriginal);
}

void suiteL08InvalidConfiguration() {
    vcp::CapacityLimit zero_original;
    VCP_CK(!zero_original.configure(0, kElement));
    VCP_CK(!zero_original.configured());

    vcp::CapacityLimit zero_element;
    VCP_CK(!zero_element.configure(kOriginal, 0));
    VCP_CK(!zero_element.configured());

    // 2^60 elements of 16 bytes overflow the byte count.
    vcp::CapacityLimit overflow;
    VCP_CK(!overflow.configure(std::uint64_t{1} << 60, kElement));
    VCP_CK(!overflow.configured());
}

void suiteL09RevertIsExact() {
    vcp::CapacityLimit limit;
    VCP_CK(limit.configure(kOriginal, kElement));
    AllocatorLog log;
    VCP_CK(limit.expand(150000, 2400000, recordingAllocator, &log) ==
           vcp::CapacityStatus::Ok);
    VCP_CK(limit.revert() == vcp::CapacityStatus::Ok);
    VCP_CK(limit.capacity() == kOriginal);
    VCP_CK(limit.allocatedBytes() == kOriginalBytes);
    VCP_CK(!limit.expanded());
    // Idempotent second revert.
    VCP_CK(limit.revert() == vcp::CapacityStatus::Ok);
    VCP_CK(limit.capacity() == kOriginal);
}

void suiteL10NotConfigured() {
    vcp::CapacityLimit limit;
    AllocatorLog log;
    VCP_CK(limit.expand(100000, 1600000, recordingAllocator, &log) ==
           vcp::CapacityStatus::NotConfigured);
    VCP_CK(limit.revert() == vcp::CapacityStatus::NotConfigured);
    VCP_CK(log.calls == 0);
}

void suiteL11FailurePreservesPreviousExpansion() {
    vcp::CapacityLimit limit;
    VCP_CK(limit.configure(kOriginal, kElement));
    AllocatorLog log;
    VCP_CK(limit.expand(100000, 1600000, recordingAllocator, &log) ==
           vcp::CapacityStatus::Ok);

    log.result = false;
    const auto status = limit.expand(200000, 3200000, recordingAllocator, &log);
    VCP_CK(status == vcp::CapacityStatus::AllocationFailed);
    // The earlier valid expansion is still applied and still reversible.
    VCP_CK(limit.capacity() == 100000);
    VCP_CK(limit.allocatedBytes() == 1600000);
    VCP_CK(limit.expanded());
    VCP_CK(limit.revert() == vcp::CapacityStatus::Ok);
    VCP_CK(limit.capacity() == kOriginal);
}

void suiteL12AllocatorContract() {
    vcp::CapacityLimit limit;
    VCP_CK(limit.configure(kOriginal, kElement));
    AllocatorLog log;
    // A null allocator fails closed instead of pretending to reserve memory.
    VCP_CK(limit.expand(60000, 960000, nullptr, &log) ==
           vcp::CapacityStatus::AllocationFailed);
    VCP_CK(limit.capacity() == kOriginal);

    // The caller's context reaches the allocator unchanged.
    VCP_CK(limit.expand(60000, 960000, recordingAllocator, &log) ==
           vcp::CapacityStatus::Ok);
    VCP_CK(log.calls == 1);
    VCP_CK(log.last_bytes == 60000 * kElement);
}

void suiteL13ByteSizeGrid() {
    const std::uint32_t sizes[] = {4, 16, 64};
    const std::uint64_t capacities[] = {kOriginal, 100000, 200000};
    for (const auto element : sizes) {
        for (const auto capacity : capacities) {
            vcp::CapacityLimit limit;
            VCP_CK(limit.configure(kOriginal, element));
            AllocatorLog log;
            VCP_CK(limit.expand(capacity, capacity * element, recordingAllocator, &log) ==
                   vcp::CapacityStatus::Ok);
            VCP_CK(limit.capacity() == capacity);
            VCP_CK(limit.allocatedBytes() == capacity * element);
            VCP_CK(limit.expanded() == (capacity != kOriginal));
        }
    }
}

} // namespace

int main() {
    std::cout << "LIMIT-001 - reversible capacity limit (C++17)\n";
#ifdef NDEBUG
    std::cout << "build: NDEBUG defined (Release-style)\n";
#else
    std::cout << "build: assertions enabled (Debug-style)\n";
#endif
    std::cout << '\n';

    VCP_CK(harnessCountsFalseCondition());

    std::cout << "original and expanded capacity\n";
    suiteL01OriginalCapacity();
    suiteL02ExpandedCapacity();
    suiteL03SameCapacitySkipsAllocation();
    suiteL13ByteSizeGrid();

    std::cout << "allocation and arithmetic failures\n";
    suiteL04AllocationFailureKeepsState();
    suiteL05InsufficientAvailable();
    suiteL06ArithmeticOverflow();
    suiteL07ShrinkRejected();
    suiteL08InvalidConfiguration();

    std::cout << "reversibility\n";
    suiteL09RevertIsExact();
    suiteL10NotConfigured();
    suiteL11FailurePreservesPreviousExpansion();
    suiteL12AllocatorContract();

    std::cout << '\n';
    if (g_failures != 0) {
        std::cerr << "LIMIT-001: FAILED - " << g_failures << " of " << g_checks
                  << " checks failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "LIMIT-001: ok - " << g_checks << " checks, 0 failed\n";
    return EXIT_SUCCESS;
}

// MEM-001 — configurable memory and streaming budget tests.
//
// Portable and deterministic: no game memory, no allocation, no ASI. Checks stay
// active under NDEBUG; the harness proves it at startup.

#include "vcp/streaming_budget.hpp"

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

vcp::StreamingBudgetConfig config(std::uint64_t ram, std::uint64_t reserve,
                                  std::uint64_t address_space, std::uint32_t share,
                                  std::uint64_t minimum) {
    vcp::StreamingBudgetConfig value{};
    value.installed_ram_mib = ram;
    value.reserved_mib = reserve;
    value.address_space_mib = address_space;
    value.streaming_share_percent = share;
    value.minimum_streaming_mib = minimum;
    return value;
}

void expectRejected(const vcp::StreamingBudgetConfig& input,
                    vcp::BudgetStatus expected, int line) {
    const auto budget = vcp::planStreamingBudget(input);
    ++g_checks;
    if (budget.ok() || budget.status != expected || budget.usable_mib != 0 ||
        budget.streaming_mib != 0 || budget.resident_mib != 0 ||
        budget.streaming_bytes != 0) {
        std::cerr << "  FAIL " << __FILE__ << ':' << line
                  << ": expected a clean rejection, got status "
                  << static_cast<int>(budget.status) << ", usable "
                  << budget.usable_mib << ", streaming " << budget.streaming_mib
                  << '\n';
        ++g_failures;
        ++g_suite_failures;
    }
}

void suiteM01DefaultBudget() {
    const auto budget = vcp::planStreamingBudget(vcp::StreamingBudgetConfig{});
    VCP_CK(budget.ok());
    VCP_CK(budget.usable_mib == 1280);
    VCP_CK(budget.streaming_mib == 768);
    VCP_CK(budget.resident_mib == 512);
    VCP_CK(budget.streaming_bytes == 768ull * vcp::kMebibyte);
}

void suiteM02ModestMachine() {
    // 1 GiB RAM, HDD: the streaming budget must fit physical headroom, not a
    // pagefile-backed number that would thrash.
    const auto budget =
        vcp::planStreamingBudget(config(1024, 512, 2048, 50, 96));
    VCP_CK(budget.ok());
    VCP_CK(budget.usable_mib == 512);
    VCP_CK(budget.streaming_mib == 256);
    VCP_CK(budget.resident_mib == 256);
    VCP_CK(budget.streaming_mib + budget.resident_mib == budget.usable_mib);
    VCP_CK(budget.streaming_mib <= 1024 - 512);
    VCP_CK(budget.streaming_bytes == 256ull * vcp::kMebibyte);
}

void suiteM03LargeAddress() {
    const auto budget =
        vcp::planStreamingBudget(config(4096, 768, 3072, 60, 96));
    VCP_CK(budget.ok());
    VCP_CK(budget.usable_mib == 2304);
    VCP_CK(budget.streaming_mib == 1382); // 2304 * 60 / 100, floored
    VCP_CK(budget.resident_mib == 922);
    VCP_CK(budget.streaming_bytes == 1382ull * vcp::kMebibyte);
}

void suiteM04ShareBounds() {
    const auto low = vcp::planStreamingBudget(config(2048, 768, 2048, 10, 96));
    VCP_CK(low.ok());
    VCP_CK(low.streaming_mib == 128);

    const auto high = vcp::planStreamingBudget(config(2048, 768, 2048, 80, 96));
    VCP_CK(high.ok());
    VCP_CK(high.streaming_mib == 1024); // exactly the no-LAA ceiling

    for (const std::uint32_t share : {0u, 9u, 81u, 100u}) {
        expectRejected(config(2048, 768, 2048, share, 96),
                       vcp::BudgetStatus::InvalidShare, __LINE__);
    }
}

void suiteM05InvalidTotals() {
    const std::uint64_t totals[] = {0, 511, 16385,
                                    std::numeric_limits<std::uint64_t>::max()};
    for (const std::uint64_t ram : totals) {
        expectRejected(config(ram, 128, 2048, 60, 96),
                       vcp::BudgetStatus::InvalidTotal, __LINE__);
    }
}

void suiteM06InvalidReserve() {
    for (const std::uint64_t reserve : {0ull, 127ull, 2048ull, 4096ull}) {
        expectRejected(config(2048, reserve, 2048, 60, 96),
                       vcp::BudgetStatus::InvalidReserve, __LINE__);
    }
}

void suiteM07InvalidAddressSpace() {
    const std::uint64_t spaces[] = {0, 1023, 3073,
                                    std::numeric_limits<std::uint64_t>::max()};
    for (const std::uint64_t address_space : spaces) {
        expectRejected(config(2048, 768, address_space, 60, 96),
                       vcp::BudgetStatus::InvalidAddressSpace, __LINE__);
    }
}

void suiteM08InvalidMinimum() {
    for (const std::uint64_t minimum : {0ull, 63ull, 1025ull}) {
        expectRejected(config(2048, 768, 2048, 60, minimum),
                       vcp::BudgetStatus::InvalidMinimum, __LINE__);
    }
}

void suiteM09InsufficientUsable() {
    // usable = 62 MiB, below the 96 MiB floor.
    expectRejected(config(512, 450, 2048, 60, 96),
                   vcp::BudgetStatus::InsufficientUsable, __LINE__);
    // usable = 124 MiB, but 60% of it (74) is below the floor.
    expectRejected(config(1024, 900, 2048, 60, 96),
                   vcp::BudgetStatus::InsufficientUsable, __LINE__);
}

void suiteM10StreamingTooLarge() {
    // 1536 usable * 80% = 1228 MiB, above the documented no-LAA ceiling.
    expectRejected(config(2048, 512, 2048, 80, 96),
                   vcp::BudgetStatus::StreamingTooLarge, __LINE__);

    // The same request is valid with LargeAddress enabled.
    const auto laa = vcp::planStreamingBudget(config(2048, 512, 3072, 80, 96));
    VCP_CK(laa.ok());
    VCP_CK(laa.usable_mib == 1536);
    VCP_CK(laa.streaming_mib == 1228);

    // Exactly 2048 MiB of streaming is the documented maximum and is accepted.
    const auto maximum = vcp::planStreamingBudget(config(4096, 512, 3072, 80, 96));
    VCP_CK(maximum.ok());
    VCP_CK(maximum.streaming_mib == 2048);
}

void suiteM11UnitConversions() {
    std::uint64_t bytes = 0;
    VCP_CK(vcp::mibToBytes(1, bytes));
    VCP_CK(bytes == 1048576);
    VCP_CK(vcp::mibToBytes(2048, bytes));
    VCP_CK(bytes == 2147483648ull);

    // Negative: multiplication overflow is rejected, output untouched.
    bytes = 42;
    VCP_CK(!vcp::mibToBytes(std::numeric_limits<std::uint64_t>::max(), bytes));
    VCP_CK(bytes == 42);

    std::uint64_t mib = 99;
    VCP_CK(vcp::bytesToMib(1048575, mib)); // floor, never rounds up
    VCP_CK(mib == 0);
    VCP_CK(vcp::bytesToMib(1572864, mib));
    VCP_CK(mib == 1);
    VCP_CK(vcp::bytesToMib(0, mib));
    VCP_CK(mib == 0);
}

void suiteM12Invariants() {
    for (const std::uint64_t ram : {2048ull, 3072ull, 4096ull}) {
        for (const std::uint64_t reserve : {512ull, 768ull, 1024ull}) {
            for (const std::uint64_t space : {2048ull, 3072ull}) {
                for (const std::uint32_t share : {10u, 50u, 60u, 80u}) {
                    const auto budget = vcp::planStreamingBudget(
                        config(ram, reserve, space, share, 96));
                    if (!budget.ok()) {
                        continue;
                    }
                    VCP_CK(budget.streaming_mib + budget.resident_mib ==
                           budget.usable_mib);
                    VCP_CK(budget.streaming_bytes ==
                           budget.streaming_mib * vcp::kMebibyte);
                    VCP_CK(budget.streaming_mib <= ram - reserve);
                    VCP_CK(budget.streaming_mib <= 2048);
                    if (space < 3072) {
                        VCP_CK(budget.streaming_mib <= 1024);
                    }
                    // Deterministic for identical input.
                    const auto again = vcp::planStreamingBudget(
                        config(ram, reserve, space, share, 96));
                    VCP_CK(again.status == budget.status);
                    VCP_CK(again.streaming_mib == budget.streaming_mib);
                    VCP_CK(again.streaming_bytes == budget.streaming_bytes);
                }
            }
        }
    }
}

void suiteM13StatusMessages() {
    const vcp::BudgetStatus statuses[] = {
        vcp::BudgetStatus::Ok,
        vcp::BudgetStatus::InvalidTotal,
        vcp::BudgetStatus::InvalidReserve,
        vcp::BudgetStatus::InvalidAddressSpace,
        vcp::BudgetStatus::InvalidShare,
        vcp::BudgetStatus::InvalidMinimum,
        vcp::BudgetStatus::InsufficientUsable,
        vcp::BudgetStatus::StreamingTooLarge,
        vcp::BudgetStatus::ArithmeticOverflow,
    };
    for (const auto status : statuses) {
        const char* message = vcp::budgetStatusMessage(status);
        VCP_CK(message != nullptr);
        VCP_CK(message[0] != '\0');
    }
}

} // namespace

int main() {
    std::cout << "MEM-001 - streaming budget (C++17)\n";
#ifdef NDEBUG
    std::cout << "build: NDEBUG defined (Release-style)\n";
#else
    std::cout << "build: assertions enabled (Debug-style)\n";
#endif
    std::cout << '\n';

    VCP_CK(harnessCountsFalseCondition());

    std::cout << "budget calculation and units\n";
    suiteM01DefaultBudget();
    suiteM02ModestMachine();
    suiteM03LargeAddress();
    suiteM04ShareBounds();
    suiteM11UnitConversions();

    std::cout << "invalid configurations\n";
    suiteM05InvalidTotals();
    suiteM06InvalidReserve();
    suiteM07InvalidAddressSpace();
    suiteM08InvalidMinimum();
    suiteM09InsufficientUsable();
    suiteM10StreamingTooLarge();

    std::cout << "invariants and messages\n";
    suiteM12Invariants();
    suiteM13StatusMessages();

    std::cout << '\n';
    if (g_failures != 0) {
        std::cerr << "MEM-001: FAILED - " << g_failures << " of " << g_checks
                  << " checks failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "MEM-001: ok - " << g_checks << " checks, 0 failed\n";
    return EXIT_SUCCESS;
}

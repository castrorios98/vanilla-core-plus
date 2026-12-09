// CORE-041: host A/B of the cooperative gateway with equal load.
// A = one mounted provider, B = three mounted providers (Physics, Gas, Owner).
// Both variants publish the same number of ticks on the same measured provider
// with the same number of subscribers. Synthetic host CPU only: not frame time
// and not an FPS claim.
#include "gateway.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace {

using namespace vcp::compat;
using namespace vcp::compat::abi;

struct Node {
    Sites observed{};
    Sites expected{};
    SiteLedger ledger{observed, expected};
    Coordinator coordinator;

    explicit Node(std::uint64_t generation)
        : ledger(observed, expected), coordinator(ledger, generation, 1) {}
};

unsigned g_calls = 0;

void VCP_ABI_CALL count_event(void* userdata, const VcpAbiEventV1*) noexcept {
    ++*static_cast<unsigned*>(userdata);
}

double percentile(std::array<double, 4096>& values, std::size_t count, double fraction) {
    std::sort(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(count));
    auto rank = static_cast<std::size_t>(fraction * static_cast<double>(count));
    if (rank >= count) rank = count - 1;
    return values[rank];
}

} // namespace

int main(int argc, char** argv) {
    long iterations = 20000;
    int providers = 1;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--iterations") == 0 && i + 1 < argc) {
            iterations = std::strtol(argv[++i], nullptr, 10);
        } else if (std::strcmp(argv[i], "--providers") == 0 && i + 1 < argc) {
            providers = static_cast<int>(std::strtol(argv[++i], nullptr, 10));
        }
    }
    if (iterations <= 0 || iterations > 4096 || (providers != 1 && providers != 3)) {
        std::printf("usage: --iterations 1..4096 --providers 1|3\n");
        return 2;
    }

    VcpAbiTableV1_1 api{};
    if (VanillaPlus_QueryAbi(1, 1, &api.v1, sizeof(api)) != VCP_ABI_OK) return 3;
    Gateway& host = gateway();

    std::uint64_t generation = 1000;
    auto measured = std::make_unique<Node>(generation++);
    if (measured->coordinator.start() != Result::Ok) return 4;
    if (host.mount(measured->coordinator, VCP_ABI_PROJECT_VEHICLE_PHYSICS) != VCP_ABI_OK) return 5;
    const auto measuredGeneration = measured->coordinator.identity().generation;

    std::array<std::unique_ptr<Node>, 2> others{};
    if (providers == 3) {
        others[0] = std::make_unique<Node>(generation++);
        others[1] = std::make_unique<Node>(generation++);
        if (others[0]->coordinator.start() != Result::Ok ||
            others[1]->coordinator.start() != Result::Ok) return 6;
        if (host.mount(others[0]->coordinator, VCP_ABI_PROJECT_GAS_STATION) != VCP_ABI_OK) return 7;
        if (host.mount(others[1]->coordinator, VCP_ABI_PROJECT_CAR_OWNER) != VCP_ABI_OK) return 8;
    }

    // Equal load: four subscribers on the measured provider in both variants.
    std::array<unsigned, 4> counters{};
    std::array<VcpAbiSubscriptionV1, 4> tokens{};
    for (std::size_t index = 0; index < counters.size(); ++index) {
        VcpAbiSubscribeV1 request{sizeof(VcpAbiSubscribeV1), 0, measuredGeneration,
                                  VCP_ABI_TICK, static_cast<std::uint32_t>(700 + index),
                                  count_event, &counters[index]};
        if (api.v1.subscribe(&request, &tokens[index], sizeof(tokens[index])) != VCP_ABI_OK) {
            return 9;
        }
    }

    std::array<double, 4096> samples{};
    double total = 0.0;
    double worst = 0.0;
    for (long index = 0; index < iterations; ++index) {
        const auto start = std::chrono::steady_clock::now();
        const auto result = host.publish(measuredGeneration, VCP_ABI_TICK,
                                         {1, static_cast<std::uint64_t>(index + 1)});
        const auto end = std::chrono::steady_clock::now();
        if (result != VCP_ABI_OK) return 10;
        const double us = std::chrono::duration<double, std::micro>(end - start).count();
        samples[static_cast<std::size_t>(index)] = us;
        total += us;
        if (us > worst) worst = us;
    }
    const auto count = static_cast<std::size_t>(iterations);
    for (unsigned counter : counters) g_calls += counter;

    std::printf("providers=%d\n", providers);
    std::printf("iterations=%ld\n", iterations);
    std::printf("callbacks=%u\n", g_calls);
    std::printf("avg_us=%.4f\n", total / static_cast<double>(count));
    std::printf("p50_us=%.4f\n", percentile(samples, count, 0.50));
    std::printf("p95_us=%.4f\n", percentile(samples, count, 0.95));
    std::printf("p99_us=%.4f\n", percentile(samples, count, 0.99));
    std::printf("max_us=%.4f\n", worst);

    for (auto& token : tokens) api.v1.unsubscribe(&token);
    if (providers == 3) {
        host.retire(others[1]->coordinator.identity().generation);
        host.retire(others[0]->coordinator.identity().generation);
    }
    host.retire(measuredGeneration);
    return 0;
}

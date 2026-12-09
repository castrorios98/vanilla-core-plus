// CORE-046 — event cost and idle cost of the compat guard.
// Host CPU only: not frame time and not an FPS claim.
#include "vcp/compat_guard.hpp"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

using namespace vcp;

constexpr std::uint32_t kMods[3] = {3, 6, 7};

std::uint32_t checksum = 0;

double nsPer(std::chrono::steady_clock::duration total, std::size_t operations) {
    const double ns = std::chrono::duration<double, std::nano>(total).count();
    return operations ? ns / static_cast<double>(operations) : 0.0;
}

} // namespace

int main(int argc, char** argv) {
    std::size_t properties = 32;
    std::size_t rounds = 500;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--properties") == 0 && i + 1 < argc) {
            properties = static_cast<std::size_t>(std::strtoul(argv[++i], nullptr, 10));
        } else if (std::strcmp(argv[i], "--rounds") == 0 && i + 1 < argc) {
            rounds = static_cast<std::size_t>(std::strtoul(argv[++i], nullptr, 10));
        }
    }
    if (properties == 0 || properties > kMaxProperties || rounds == 0 || rounds > 4096) {
        std::printf("usage: --properties 1..64 --rounds 1..4096\n");
        return 2;
    }

    // A — full cooperative cycle per property: intend, evaluate, conclude.
    CompatGuard guard;
    static PropertySpec specs[kMaxProperties];
    for (std::size_t i = 0; i < properties; ++i) {
        specs[i].owner_mod = kMods[i % 3];
        specs[i].write_budget = 250;
    }
    if (!guard.configure(specs, properties)) return 3;
    for (std::uint32_t mod : kMods) guard.setConsent(mod, Consent::Allowed);
    if (!guard.beginEpoch(1)) return 4;

    std::size_t cycles = 0;
    const auto cycleStart = std::chrono::steady_clock::now();
    for (std::size_t round = 0; round < rounds; ++round) {
        for (std::size_t i = 0; i < properties; ++i) {
            const std::uint32_t value = static_cast<std::uint32_t>(round + 1);
            guard.intend(i, specs[i].owner_mod, value);
            std::uint32_t write = 0;
            if (guard.evaluate(i, &write) == Outcome::Apply) {
                guard.conclude(i, CompatGuard::WriteResult::Success);
                checksum += write;
            }
            ++cycles;
        }
    }
    const auto cycleEnd = std::chrono::steady_clock::now();

    // B — preventive feature evaluation over the same provider table.
    FeatureGate gate;
    static ProviderInfo providers[kMaxProviders];
    for (std::size_t i = 0; i < kMaxProviders; ++i) {
        providers[i].mod = static_cast<std::uint32_t>(10 + i);
        providers[i].present = true;
        providers[i].consent = Consent::Allowed;
        providers[i].capabilities = kVcpCapTick | kVcpCapRadarMap | kVcpCapFuelState;
    }
    static FeatureSpec features[kMaxFeatures];
    for (std::size_t i = 0; i < kMaxFeatures; ++i) {
        features[i].id = static_cast<std::uint32_t>(i + 1);
        features[i].provider_mod = providers[i % kMaxProviders].mod;
        features[i].required_capabilities = kVcpCapTick;
        features[i].optional_dependency_mod = providers[(i + 1) % kMaxProviders].mod;
    }
    std::size_t decisions = 0;
    const auto gateStart = std::chrono::steady_clock::now();
    for (std::size_t round = 0; round < rounds; ++round) {
        for (std::size_t i = 0; i < kMaxFeatures; ++i) {
            const FeatureDecision decision = gate.evaluate(features[i], providers, kMaxProviders);
            if (decision.allowed()) ++decisions;
        }
    }
    const auto gateEnd = std::chrono::steady_clock::now();

    // C — polling baseline: re-check every property every round, the way a
    // timer-driven guard would. This is the A of the A/B.
    std::size_t polls = 0;
    const auto pollStart = std::chrono::steady_clock::now();
    for (std::size_t round = 0; round < rounds; ++round) {
        for (std::size_t i = 0; i < properties; ++i) {
            std::uint32_t write = 0;
            checksum += static_cast<std::uint32_t>(guard.evaluate(i, &write));
            ++polls;
        }
    }
    const auto pollEnd = std::chrono::steady_clock::now();

    // Idle: no events, so no work and no polling. The loop must not touch state.
    const std::uint64_t before = guard.events();
    const auto idleStart = std::chrono::steady_clock::now();
    for (std::size_t i = 0; i < 1000000; ++i) checksum += i & 1u;
    const auto idleEnd = std::chrono::steady_clock::now();
    const std::uint64_t after = guard.events();

    std::printf("properties=%zu\nrounds=%zu\ncycles=%zu\ndecisions=%zu\n",
                properties, rounds, cycles, decisions);
    std::printf("cycle_ns_per_property=%.1f\n", nsPer(cycleEnd - cycleStart, cycles));
    std::printf("feature_ns_per_decision=%.1f\n", nsPer(gateEnd - gateStart, rounds * kMaxFeatures));
    std::printf("polls=%zu\npoll_ns_per_property=%.1f\n", polls, nsPer(pollEnd - pollStart, polls));
    std::printf("idle_events_delta=%llu\n", static_cast<unsigned long long>(after - before));
    std::printf("idle_loop_ns_per_iteration=%.2f\n",
                nsPer(idleEnd - idleStart, 1000000));
    std::printf("sizeof_guard=%zu\nsizeof_gate=%zu\nchecksum=%u\n", sizeof(CompatGuard),
                sizeof(FeatureGate), checksum);
    return 0;
}

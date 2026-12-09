// CORE-041: cooperative interop regressions for Physics / Gas Station / Car Owner.
// Host only: synthetic coordinators, no GTA, no native hook, no other mod binary.
#include "gateway.hpp"

#include "vcp/coop_handoff.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>

namespace {

using namespace vcp::compat;
using namespace vcp::compat::abi;

#define CHECK(condition) do { if (!(condition)) { std::cerr << "Line " << __LINE__ \
    << ": " << #condition << '\n'; return EXIT_FAILURE; } } while (false)

constexpr std::uint32_t kCore = VCP_ABI_PROJECT_CORE_PLUS;
constexpr std::uint32_t kGas = VCP_ABI_PROJECT_GAS_STATION;
constexpr std::uint32_t kOwner = VCP_ABI_PROJECT_CAR_OWNER;
constexpr std::uint32_t kPhysics = VCP_ABI_PROJECT_VEHICLE_PHYSICS;

// One independent provider. The ledger outlives the coordinator by declaration.
struct Node {
    Sites observed{};
    Sites expected{};
    SiteLedger ledger{observed, expected};
    Coordinator coordinator;

    explicit Node(std::uint64_t generation, std::uint32_t sites = VCP_COMPAT_ALL_SITES)
        : ledger(observed, expected), coordinator(ledger, generation, 1, sites) {}
};

struct Counter {
    unsigned count{};
    std::uint64_t epoch{};
    std::uint64_t sequence{};
};

void VCP_ABI_CALL count_event(void* userdata, const VcpAbiEventV1* event) noexcept {
    auto& counter = *static_cast<Counter*>(userdata);
    if (!event || event->struct_size != sizeof(*event)) return;
    ++counter.count;
    counter.epoch = event->epoch;
    counter.sequence = event->sequence;
}

void VCP_ABI_CALL discard(void*, const VcpAbiEventV1*) noexcept {}

std::uint64_t nextGeneration = 100;

std::unique_ptr<Node> makeNode(std::uint32_t sites = VCP_COMPAT_ALL_SITES) {
    return std::make_unique<Node>(nextGeneration++, sites);
}

VcpAbiSubscribeV1 request(std::uint64_t generation, std::uint32_t consumer,
                          VcpAbiCallbackV1 callback = discard) {
    VcpAbiSubscribeV1 value{sizeof(VcpAbiSubscribeV1), 0, generation, VCP_ABI_TICK,
                            consumer, callback, nullptr};
    return value;
}

} // namespace

int main() {
    Gateway& host = gateway();
    VcpAbiTableV1_1 api{};
    CHECK(VanillaPlus_QueryAbi(1, 1, &api.v1, sizeof(api)) == VCP_ABI_OK);
    CHECK(api.v1.minor == VCP_ABI_MINOR_PROJECT_ID && api.discover_project);
    // Incompatible versions must fail closed and preserve the caller's buffer.
    VcpAbiTableV1_1 untouched{};
    untouched.v1.major = 0xDEAD;
    CHECK(VanillaPlus_QueryAbi(2, 0, &untouched.v1, sizeof(untouched)) == VCP_ABI_VERSION);
    CHECK(untouched.v1.major == 0xDEAD);
    CHECK(VanillaPlus_QueryAbi(1, 2, &untouched.v1, sizeof(untouched)) == VCP_ABI_VERSION);
    CHECK(untouched.v1.major == 0xDEAD);

    VcpAbiProviderV1 description{};
    description.generation = 0x5A5A;

    // 1. Absence: no provider at all.
    CHECK(host.discoverProject(kPhysics, 0, 0, &description, sizeof(description)) == VCP_ABI_ABSENT);
    CHECK(description.generation == 0x5A5A);

    // 2. Load order: every permutation of Physics / Gas / Owner gives the same
    //    per-project answer and the same global ambiguity.
    const std::array<std::array<std::uint32_t, 3>, 6> orders{{
        {kPhysics, kGas, kOwner}, {kPhysics, kOwner, kGas}, {kGas, kPhysics, kOwner},
        {kGas, kOwner, kPhysics}, {kOwner, kPhysics, kGas}, {kOwner, kGas, kPhysics},
    }};
    for (const auto& order : orders) {
        std::array<std::unique_ptr<Node>, 3> nodes{};
        std::array<std::uint64_t, 3> generations{};
        for (std::size_t index = 0; index < order.size(); ++index) {
            nodes[index] = makeNode();
            CHECK(nodes[index]->coordinator.start() == Result::Ok);
            // identity() is empty until the coordinator is active.
            generations[index] = nodes[index]->coordinator.identity().generation;
            CHECK(generations[index] != 0);
            CHECK(host.mount(nodes[index]->coordinator, order[index]) == VCP_ABI_OK);
        }
        for (std::size_t index = 0; index < order.size(); ++index) {
            CHECK(api.discover_project(order[index], VCP_ABI_CAP_TICK, 0, &description,
                                       sizeof(description)) == VCP_ABI_OK);
            if (description.generation != generations[index]) {
                std::cerr << "project " << order[index] << " got " << description.generation
                          << " expected " << generations[index] << '\n';
                return EXIT_FAILURE;
            }
        }
        // Global discovery stays ambiguous even when only one provider matches.
        CHECK(api.v1.discover(VCP_ABI_CAP_TICK, 0, &description, sizeof(description)) ==
              VCP_ABI_AMBIGUOUS);
        // A project that is not mounted is UNSUPPORTED, not a fallback.
        CHECK(api.discover_project(VCP_ABI_PROJECT_GPS, 0, 0, &description,
                                   sizeof(description)) == VCP_ABI_UNSUPPORTED);
        // 3. Duplicate registration: a second provider for a mounted project is
        //    refused and the first one keeps its generation.
        auto duplicate = makeNode();
        CHECK(duplicate->coordinator.start() == Result::Ok);
        CHECK(host.mount(duplicate->coordinator, order[0]) == VCP_ABI_DUPLICATE);
        CHECK(duplicate->coordinator.close() == Result::Ok);
        CHECK(api.discover_project(order[0], 0, 0, &description, sizeof(description)) ==
              VCP_ABI_OK);
        CHECK(description.generation == generations[0]);
        // 4. Revocation in any order leaves no provider behind.
        for (std::size_t index = order.size(); index-- > 0;) {
            CHECK(host.retire(generations[index]) == VCP_ABI_OK);
            // While another provider stays mounted the project is unsupported;
            // the last retirement leaves nothing to discover.
            CHECK(api.discover_project(order[index], 0, 0, &description,
                                       sizeof(description)) != VCP_ABI_OK);
        }
        CHECK(host.discover(0, 0, &description, sizeof(description)) == VCP_ABI_ABSENT);
    }

    // 5. Independent publication: two providers drive their own subscribers and
    //    one provider's publish never reaches the other's consumer.
    auto physics = makeNode(VCP_ABI_CAP_TICK);
    auto owner = makeNode();
    CHECK(physics->coordinator.start() == Result::Ok && owner->coordinator.start() == Result::Ok);
    CHECK(host.mount(physics->coordinator, kPhysics) == VCP_ABI_OK);
    CHECK(host.mount(owner->coordinator, kOwner) == VCP_ABI_OK);
    const auto physicsGeneration = physics->coordinator.identity().generation;
    const auto ownerGeneration = owner->coordinator.identity().generation;

    Counter physicsTicks{}, ownerTicks{};
    auto physicsRequest = request(physicsGeneration, 41, count_event);
    physicsRequest.userdata = &physicsTicks;
    VcpAbiSubscriptionV1 physicsToken{};
    CHECK(api.v1.subscribe(&physicsRequest, &physicsToken, sizeof(physicsToken)) == VCP_ABI_OK);
    CHECK(physicsToken.generation == physicsGeneration);

    auto ownerRequest = request(ownerGeneration, 42, count_event);
    ownerRequest.userdata = &ownerTicks;
    VcpAbiSubscriptionV1 ownerToken{};
    CHECK(api.v1.subscribe(&ownerRequest, &ownerToken, sizeof(ownerToken)) == VCP_ABI_OK);

    // 6. Receipts before the first tick: the first receipt is accepted once and
    //    a duplicate is never delivered twice (contrast with OWNER-032).
    CHECK(host.publish(physicsGeneration, VCP_ABI_TICK, {1, 1}) == VCP_ABI_OK);
    CHECK(physicsTicks.count == 1 && physicsTicks.epoch == 1 && physicsTicks.sequence == 1);
    CHECK(host.publish(physicsGeneration, VCP_ABI_TICK, {1, 1}) == VCP_ABI_REJECTED);
    CHECK(physicsTicks.count == 1);
    CHECK(host.publish(physicsGeneration, VCP_ABI_TICK, {1, 2}) == VCP_ABI_OK);
    CHECK(physicsTicks.count == 2 && physicsTicks.sequence == 2);
    CHECK(host.publish(physicsGeneration, VCP_ABI_TICK, {1, 2}) == VCP_ABI_REJECTED);
    CHECK(physicsTicks.count == 2);
    // An older sequence is rejected, never replayed. A foreign epoch is invalid
    // for a tick site: only a restart notice may advance the epoch.
    CHECK(host.publish(physicsGeneration, VCP_ABI_TICK, {1, 1}) == VCP_ABI_REJECTED);
    CHECK(host.publish(physicsGeneration, VCP_ABI_TICK, {0, 9}) == VCP_ABI_INVALID);
    CHECK(host.publish(physicsGeneration, VCP_ABI_TICK, {2, 9}) == VCP_ABI_INVALID);
    CHECK(physicsTicks.count == 2);

    // 7. Duplicate subscription from the same consumer is refused.
    VcpAbiSubscriptionV1 duplicateToken{};
    CHECK(api.v1.subscribe(&physicsRequest, &duplicateToken, sizeof(duplicateToken)) ==
          VCP_ABI_DUPLICATE);

    // 8. The other provider publishes on its own stream only.
    CHECK(host.publish(ownerGeneration, VCP_ABI_TICK, {1, 1}) == VCP_ABI_OK);
    CHECK(ownerTicks.count == 1 && physicsTicks.count == 2);
    // A site a provider did not declare stays unsupported.
    CHECK(host.publish(physicsGeneration, VCP_ABI_RADAR_MAP, {1, 3}) == VCP_ABI_UNSUPPORTED);

    // 9. Logical unload with a live consumer is refused, then succeeds and the
    //    retired generation never calls back again.
    CHECK(host.retire(physicsGeneration) == VCP_ABI_BUSY);
    CHECK(api.v1.unsubscribe(&physicsToken) == VCP_ABI_OK);
    CHECK(host.activeSubscriptions() == 1);
    CHECK(host.retire(physicsGeneration) == VCP_ABI_OK);
    CHECK(host.activeSubscriptions() == 1);
    const unsigned late = physicsTicks.count;
    CHECK(host.publish(physicsGeneration, VCP_ABI_TICK, {1, 3}) == VCP_ABI_STALE);
    CHECK(physicsTicks.count == late);
    CHECK(api.v1.subscribe(&physicsRequest, &duplicateToken, sizeof(duplicateToken)) ==
          VCP_ABI_STALE);
    CHECK(api.v1.unsubscribe(&physicsToken) == VCP_ABI_STALE);
    CHECK(host.publish(ownerGeneration, VCP_ABI_TICK, {1, 2}) == VCP_ABI_OK);
    CHECK(ownerTicks.count == 2);

    // 10. Bounded resources: four mounted providers, the fifth is refused.
    std::array<std::unique_ptr<Node>, 4> extra{};
    const std::array<std::uint32_t, 3> freeProjects{kCore, kGas, VCP_ABI_PROJECT_GPS};
    for (std::size_t index = 0; index < freeProjects.size(); ++index) {
        extra[index] = makeNode();
        CHECK(extra[index]->coordinator.start() == Result::Ok);
        CHECK(host.mount(extra[index]->coordinator, freeProjects[index]) == VCP_ABI_OK);
    }
    auto overflow = makeNode();
    CHECK(overflow->coordinator.start() == Result::Ok);
    CHECK(host.mount(overflow->coordinator, VCP_ABI_PROJECT_TRAFFIC_AI) == VCP_ABI_CAPACITY);
    CHECK(overflow->coordinator.close() == Result::Ok);
    for (std::size_t index = 0; index < freeProjects.size(); ++index) {
        CHECK(host.retire(extra[index]->coordinator.identity().generation) == VCP_ABI_OK);
    }
    CHECK(api.v1.unsubscribe(&ownerToken) == VCP_ABI_OK);
    CHECK(host.retire(ownerGeneration) == VCP_ABI_OK);
    CHECK(host.activeSubscriptions() == 0);

    // 11. Cooperative handoff policy: disabled by default, never invents facts.
    using vcp::Consent;
    using vcp::Denial;
    {
        vcp::HandoffFacts facts{};
        auto decision = vcp::decide_handoff(facts);
        CHECK(decision.consent == Consent::Denied && decision.denial == Denial::Absent);
        CHECK(!decision.allows_action());

        facts.provider_present = true;  // fuel still unknown
        decision = vcp::decide_handoff(facts);
        CHECK(decision.consent == Consent::Unknown && !decision.allows_action());

        facts.fuel_known = true;
        facts.fuel_zero = true;
        decision = vcp::decide_handoff(facts);
        CHECK(decision.consent == Consent::Denied && decision.denial == Denial::FuelZero);
        CHECK(!decision.allows_action());

        facts.fuel_zero = false;
        decision = vcp::decide_handoff(facts);
        CHECK(decision.consent == Consent::Allowed && decision.allows_action());

        // Mission protection wins even with a full tank.
        facts.mission_protected = true;
        decision = vcp::decide_handoff(facts);
        CHECK(decision.denial == Denial::Mission && !decision.allows_action());

        // Conflict is reported before any other fact.
        facts.conflict = true;
        decision = vcp::decide_handoff(facts);
        CHECK(decision.denial == Denial::Conflict && !decision.allows_action());
        CHECK(!vcp::any_capability_enabled(vcp::kDisabledCapabilities));
    }

    std::cout << "interop load order, duplicates, revocation, late callbacks, receipts and"
                 " handoff policy passed\n";
    return EXIT_SUCCESS;
}

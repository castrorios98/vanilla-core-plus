#include "vcp/police_identity.hpp"
#include "vcp/tick_broker.hpp"
#include "vcp/coop_abi.h"
#include "vcp/compat_abi.h"

#include <cstdlib>
#include <iostream>

using namespace vcp;

namespace {

int failures = 0;

#define CHECK(expr) do { \
    if (!(expr)) { \
        std::cerr << "FAILED line " << __LINE__ << ": " #expr << "\n"; \
        ++failures; \
    } \
} while (false)

void testGameRestart() {
    TickBroker broker(PoliceIdentityProvider::kProjectId);
    PoliceIdentityProvider provider(broker);

    VcpAbiEventV1 event{};
    event.struct_size = sizeof(VcpAbiEventV1);
    event.site = VCP_ABI_TICK;
    event.epoch = 1;
    event.sequence = 10;
    provider.onCompatEvent(&event);

    auto snap1 = provider.snapshot();
    CHECK(snap1.valid);
    CHECK(snap1.epoch == 1);
    CHECK(snap1.sequence == 10);

    provider.onTick({0, 0});

    VcpCoopEvent coop_event{};
    coop_event.struct_size = sizeof(VcpCoopEvent);
    coop_event.kind = VCP_COOP_RESTART;
    coop_event.generation = 2;
    coop_event.epoch = 1;
    coop_event.sequence = 1;
    coop_event.frame = 100;
    provider.onCoopEvent(&coop_event, sizeof(coop_event));

    auto snap2 = provider.snapshot();
    CHECK(snap2.valid);
    CHECK(snap2.generation == 2);
    CHECK(snap2.epoch == 1);
    CHECK(snap2.sequence == 1);
}

void testDeletedEntityReuse() {
    TickBroker broker(PoliceIdentityProvider::kProjectId);
    PoliceIdentityProvider provider(broker);

    VcpCoopEvent event1{};
    event1.struct_size = sizeof(VcpCoopEvent);
    event1.kind = VCP_COOP_TICK;
    event1.generation = 1;
    event1.epoch = 1;
    event1.sequence = 100;
    event1.frame = 500;
    provider.onCoopEvent(&event1, sizeof(event1));

    auto snap1 = provider.snapshot();
    CHECK(snap1.valid);
    CHECK(snap1.generation == 1);
    CHECK(snap1.sequence == 100);

    VcpCoopEvent event2{};
    event2.struct_size = sizeof(VcpCoopEvent);
    event2.kind = VCP_COOP_TICK;
    event2.generation = 2;
    event2.epoch = 1;
    event2.sequence = 1;
    event2.frame = 501;
    provider.onCoopEvent(&event2, sizeof(event2));

    auto snap2 = provider.snapshot();
    CHECK(snap2.valid);
    CHECK(snap2.generation == 2);
    CHECK(snap2.sequence == 1);
}

void testDriverChange() {
    TickBroker broker(PoliceIdentityProvider::kProjectId);
    PoliceIdentityProvider provider(broker);

    VcpCoopEvent event1{};
    event1.struct_size = sizeof(VcpCoopEvent);
    event1.kind = VCP_COOP_TICK;
    event1.generation = 1;
    event1.epoch = 1;
    event1.sequence = 10;
    event1.frame = 100;
    provider.onCoopEvent(&event1, sizeof(event1));

    auto snap1 = provider.snapshot();
    CHECK(snap1.valid);
    CHECK(snap1.generation == 1);

    VcpCoopEvent event2{};
    event2.struct_size = sizeof(VcpCoopEvent);
    event2.kind = VCP_COOP_TICK;
    event2.generation = 1;
    event2.epoch = 2;
    event2.sequence = 1;
    event2.frame = 101;
    provider.onCoopEvent(&event2, sizeof(event2));

    auto snap2 = provider.snapshot();
    CHECK(snap2.valid);
    CHECK(snap2.generation == 1);
    CHECK(snap2.epoch == 2);
    CHECK(snap2.sequence == 1);
}

void testIncorrectGeneration() {
    TickBroker broker(PoliceIdentityProvider::kProjectId);
    PoliceIdentityProvider provider(broker);

    VcpCoopEvent event1{};
    event1.struct_size = sizeof(VcpCoopEvent);
    event1.kind = VCP_COOP_TICK;
    event1.generation = 1;
    event1.epoch = 1;
    event1.sequence = 10;
    event1.frame = 100;
    provider.onCoopEvent(&event1, sizeof(event1));

    CHECK(provider.snapshot().valid);

    VcpCoopEvent event2{};
    event2.struct_size = sizeof(VcpCoopEvent);
    event2.kind = VCP_COOP_TICK;
    event2.generation = 999;
    event2.epoch = 1;
    event2.sequence = 11;
    event2.frame = 101;
    provider.onCoopEvent(&event2, sizeof(event2));

    auto snap = provider.snapshot();
    CHECK(snap.valid);
    CHECK(snap.generation == 1);
    CHECK(snap.sequence == 10);
}

void testMissionInterference() {
    TickBroker broker(PoliceIdentityProvider::kProjectId);
    PoliceIdentityProvider provider(broker);

    VcpAbiEventV1 event{};
    event.struct_size = sizeof(VcpAbiEventV1);
    event.site = VCP_ABI_RADAR_MAP;
    event.epoch = 1;
    event.sequence = 10;
    provider.onCompatEvent(&event);

    auto snap1 = provider.snapshot();
    CHECK(!snap1.valid);

    event.site = VCP_ABI_TICK;
    event.epoch = 2;
    event.sequence = 20;
    provider.onCompatEvent(&event);

    auto snap2 = provider.snapshot();
    CHECK(snap2.valid);
    CHECK(snap2.site == VCP_ABI_TICK);
    CHECK(snap2.epoch == 2);
    CHECK(snap2.sequence == 20);
}

void testEventOverflowLoss() {
    TickBroker broker(PoliceIdentityProvider::kProjectId);
    PoliceIdentityProvider provider(broker);

    VcpCoopEvent event1{};
    event1.struct_size = sizeof(VcpCoopEvent);
    event1.kind = VCP_COOP_TICK;
    event1.generation = 1;
    event1.epoch = 1;
    event1.sequence = 10;
    event1.frame = 100;
    provider.onCoopEvent(&event1, sizeof(event1));

    CHECK(provider.snapshot().valid);

    VcpCoopEvent event2{};
    event2.struct_size = sizeof(VcpCoopEvent);
    event2.kind = VCP_COOP_TICK;
    event2.generation = 1;
    event2.epoch = 1;
    event2.sequence = 15;
    event2.frame = 105;
    provider.onCoopEvent(&event2, sizeof(event2));

    auto snap = provider.snapshot();
    CHECK(snap.valid);
    CHECK(snap.sequence == 15);

    VcpCoopEvent event3{};
    event3.struct_size = sizeof(VcpCoopEvent);
    event3.kind = VCP_COOP_TICK;
    event3.generation = 1;
    event3.epoch = 1;
    event3.sequence = 12;
    event3.frame = 102;
    provider.onCoopEvent(&event3, sizeof(event3));

    auto snap2 = provider.snapshot();
    CHECK(snap2.valid);
    CHECK(snap2.sequence == 15);
}

void testAbsentProducer() {
    TickBroker broker(PoliceIdentityProvider::kProjectId);
    PoliceIdentityProvider provider(broker);

    auto snap1 = provider.snapshot();
    CHECK(!snap1.valid);

    provider.onTick({0, 0});
    auto snap2 = provider.snapshot();
    CHECK(!snap2.valid);

    provider.onCompatEvent(nullptr);
    auto snap3 = provider.snapshot();
    CHECK(!snap3.valid);

    VcpAbiEventV1 event{};
    event.struct_size = sizeof(VcpAbiEventV1);
    event.site = VCP_ABI_TICK;
    event.epoch = 1;
    event.sequence = 1;
    provider.onCompatEvent(&event);

    auto snap4 = provider.snapshot();
    CHECK(snap4.valid);
}

void testExclusiveAuthorityUnproven() {
    TickBroker broker(PoliceIdentityProvider::kProjectId);
    PoliceIdentityProvider provider(broker);

    VcpCoopEvent event{};
    event.struct_size = sizeof(VcpCoopEvent);
    event.kind = VCP_COOP_TICK;
    event.generation = 0;
    event.epoch = 1;
    event.sequence = 1;
    event.frame = 100;
    provider.onCoopEvent(&event, sizeof(event));

    auto snap1 = provider.snapshot();
    CHECK(!snap1.valid);

    event.generation = 1;
    provider.onCoopEvent(&event, sizeof(event));

    auto snap2 = provider.snapshot();
    CHECK(snap2.valid);
    CHECK(snap2.generation == 1);
}

void testValueCopiedSnapshots() {
    TickBroker broker(PoliceIdentityProvider::kProjectId);
    PoliceIdentityProvider provider(broker);

    VcpCoopEvent event{};
    event.struct_size = sizeof(VcpCoopEvent);
    event.kind = VCP_COOP_TICK;
    event.generation = 1;
    event.epoch = 1;
    event.sequence = 10;
    event.frame = 100;
    provider.onCoopEvent(&event, sizeof(event));

    auto snap1 = provider.snapshot();
    auto snap2 = provider.snapshot();

    CHECK(snap1.valid);
    CHECK(snap2.valid);
    CHECK(snap1.generation == snap2.generation);
    CHECK(snap1.epoch == snap2.epoch);
    CHECK(snap1.sequence == snap2.sequence);

    VcpCoopEvent event2{};
    event2.struct_size = sizeof(VcpCoopEvent);
    event2.kind = VCP_COOP_TICK;
    event2.generation = 1;
    event2.epoch = 1;
    event2.sequence = 11;
    event2.frame = 101;
    provider.onCoopEvent(&event2, sizeof(event2));

    auto snap3 = provider.snapshot();
    CHECK(snap3.sequence == 11);
    CHECK(snap1.sequence == 10);
}

void testAbiV1Compatibility() {
    TickBroker broker(PoliceIdentityProvider::kProjectId);
    PoliceIdentityProvider provider(broker);

    VcpAbiEventV1 event{};
    event.struct_size = sizeof(VcpAbiEventV1);
    event.site = VCP_ABI_TICK;
    event.epoch = 1;
    event.sequence = 100;
    provider.onCompatEvent(&event);

    auto snap = provider.snapshot();
    CHECK(snap.valid);
    CHECK(snap.site == VCP_ABI_TICK);
    CHECK(snap.epoch == 1);
    CHECK(snap.sequence == 100);

    VcpAbiEventV1 event_v1_1{};
    event_v1_1.struct_size = sizeof(VcpAbiEventV1);
    event_v1_1.site = VCP_ABI_TICK;
    event_v1_1.epoch = 2;
    event_v1_1.sequence = 200;
    provider.onCompatEvent(&event_v1_1);

    auto snap2 = provider.snapshot();
    CHECK(snap2.valid);
    CHECK(snap2.epoch == 2);
    CHECK(snap2.sequence == 200);
}

void testFallbackBehavior() {
    TickBroker broker(PoliceIdentityProvider::kProjectId);
    PoliceIdentityProvider provider(broker);

    provider.onTick({0, 0});
    CHECK(!provider.snapshot().valid);

    VcpAbiEventV1 bad_event{};
    bad_event.struct_size = 0;
    bad_event.site = VCP_ABI_TICK;
    bad_event.epoch = 1;
    bad_event.sequence = 1;
    provider.onCompatEvent(&bad_event);
    CHECK(!provider.snapshot().valid);

    bad_event.struct_size = sizeof(VcpAbiEventV1);
    bad_event.site = VCP_ABI_RADAR_MAP;
    bad_event.epoch = 1;
    bad_event.sequence = 1;
    provider.onCompatEvent(&bad_event);
    CHECK(!provider.snapshot().valid);
}

void testStaleEventRejection() {
    TickBroker broker(PoliceIdentityProvider::kProjectId);
    PoliceIdentityProvider provider(broker);

    VcpCoopEvent event{};
    event.struct_size = sizeof(VcpCoopEvent);
    event.kind = VCP_COOP_TICK;
    event.generation = 1;
    event.epoch = 5;
    event.sequence = 100;
    event.frame = 500;
    provider.onCoopEvent(&event, sizeof(event));

    auto snap1 = provider.snapshot();
    CHECK(snap1.valid);
    CHECK(snap1.epoch == 5);
    CHECK(snap1.sequence == 100);

    VcpCoopEvent stale_event{};
    stale_event.struct_size = sizeof(VcpCoopEvent);
    stale_event.kind = VCP_COOP_TICK;
    stale_event.generation = 1;
    stale_event.epoch = 5;
    stale_event.sequence = 99;
    stale_event.frame = 499;
    provider.onCoopEvent(&stale_event, sizeof(stale_event));

    auto snap2 = provider.snapshot();
    CHECK(snap2.valid);
    CHECK(snap2.sequence == 100);

    VcpCoopEvent stale_event2{};
    stale_event2.struct_size = sizeof(VcpCoopEvent);
    stale_event2.kind = VCP_COOP_TICK;
    stale_event2.generation = 1;
    stale_event2.epoch = 4;
    stale_event2.sequence = 200;
    stale_event2.frame = 498;
    provider.onCoopEvent(&stale_event2, sizeof(stale_event2));

    auto snap3 = provider.snapshot();
    CHECK(snap3.valid);
    CHECK(snap3.epoch == 5);
    CHECK(snap3.sequence == 100);
}

} // namespace

int main() {
    testGameRestart();
    testDeletedEntityReuse();
    testDriverChange();
    testIncorrectGeneration();
    testMissionInterference();
    testEventOverflowLoss();
    testAbsentProducer();
    testExclusiveAuthorityUnproven();
    testValueCopiedSnapshots();
    testAbiV1Compatibility();
    testFallbackBehavior();
    testStaleEventRejection();

    if (failures == 0) {
        std::cout << "All PoliceIdentityProvider tests passed\n";
        return EXIT_SUCCESS;
    }
    std::cerr << failures << " test(s) failed\n";
    return EXIT_FAILURE;
}
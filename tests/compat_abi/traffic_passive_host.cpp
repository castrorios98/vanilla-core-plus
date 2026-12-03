#include "gateway.hpp"
#include "traffic_passive.hpp"
#include "../compat/win32_module.hpp"

#include <cstdlib>
#include <iostream>

namespace {

using namespace vcp::compat;
using namespace vcp::compat::abi;
constexpr auto traffic = VCP_ABI_PROJECT_TRAFFIC_AI;
constexpr auto required = VCP_ABI_CAP_TICK | VCP_ABI_CAP_RESTART;

#define CHECK(condition) do { if (!(condition)) { std::cerr << "Line " << __LINE__ \
    << ": " << #condition << '\n'; return false; } } while (false)

struct Client {
    Win32Module module;
    TrafficPassiveAttach attach{};
    TrafficPassiveDetach detach{};
    TrafficPassiveRead read{};

    bool load(const wchar_t* path) {
        if (!module.load(path)) return false;
        attach = module.exported<TrafficPassiveAttach>("TrafficAttach");
        detach = module.exported<TrafficPassiveDetach>("TrafficDetach");
        read = module.exported<TrafficPassiveRead>("TrafficRead");
        return attach && detach && read;
    }

    bool reports(uint64_t epoch, uint64_t sequence, uint64_t ticks, bool active) const {
        TrafficPassiveSnapshot snapshot{};
        read(&snapshot);
        return snapshot.epoch == epoch && snapshot.last_tick == sequence && snapshot.ticks == ticks &&
               snapshot.active == static_cast<uint32_t>(active);
    }
};

VcpAbiUnregisterV1 actualUnsubscribe{};
bool failRemoval{};

void VCP_ABI_CALL ignore(void*, const VcpAbiEventV1*) noexcept {}

void VCP_ABI_CALL countMap(void* data, const VcpAbiEventV1* event) noexcept {
    if (event->site == VCP_ABI_RADAR_MAP) ++*static_cast<unsigned*>(data);
}

VcpAbiResult VCP_ABI_CALL refuseOnce(const VcpAbiSubscriptionV1* token) noexcept {
    if (!failRemoval) return actualUnsubscribe(token);
    failRemoval = false;
    return VCP_ABI_BUSY;
}

VcpAbiResult VCP_ABI_CALL queryWithFault(uint32_t major, uint32_t minor, VcpAbiTableV1* out,
                                       uint32_t size) noexcept {
    const auto result = VanillaPlus_QueryAbi(major, minor, out, size);
    if (result == VCP_ABI_OK) {
        actualUnsubscribe = out->unsubscribe;
        out->unsubscribe = refuseOnce;
    }
    return result;
}

VcpAbiResult VCP_ABI_CALL queryLegacy(uint32_t major, uint32_t, VcpAbiTableV1* out,
                                     uint32_t size) noexcept {
    return VanillaPlus_QueryAbi(major, VCP_ABI_MINOR, out, size);
}

VcpAbiResult VCP_ABI_CALL queryMalformed(uint32_t major, uint32_t minor, VcpAbiTableV1* out,
                                        uint32_t size) noexcept {
    const auto result = VanillaPlus_QueryAbi(major, minor, out, size);
    if (result == VCP_ABI_OK) out->struct_size = sizeof(*out);
    return result;
}

bool scenario(const wchar_t* path) {
    auto& host = gateway();
    constexpr auto query = VanillaPlus_QueryAbi;
    Client client;
    CHECK(client.load(path));
    CHECK(client.attach(nullptr) == VCP_ABI_ABSENT && client.attach(query) == VCP_ABI_ABSENT);
    CHECK(client.attach(queryLegacy) == VCP_ABI_VERSION && client.attach(queryMalformed) == VCP_ABI_INVALID);
    CHECK(client.reports(0, 0, 0, false));

    const Sites expected{};
    Sites bytes{};
    SiteLedger ledger(bytes, expected), otherLedger(expected, expected);
    Coordinator tickOnly(ledger, 1, 1, VCP_ABI_CAP_TICK);
    CHECK(tickOnly.start() == Result::Ok && host.mount(tickOnly) == VCP_ABI_OK);
    CHECK(client.attach(query) == VCP_ABI_UNSUPPORTED);
    CHECK(host.publish(1, VCP_ABI_TICK, {1, 1}) == VCP_ABI_OK && client.reports(0, 0, 0, false));
    CHECK(host.retire(1) == VCP_ABI_OK);

    Coordinator other(otherLedger, 2, 1, required);
    CHECK(other.start() == Result::Ok && host.mount(other, VCP_ABI_PROJECT_GPS) == VCP_ABI_OK);
    CHECK(client.attach(query) == VCP_ABI_UNSUPPORTED);
    Coordinator core(ledger, 3, 1);
    CHECK(core.start() == Result::Ok && host.mount(core) == VCP_ABI_OK);
    CHECK(client.attach(query) == VCP_ABI_AMBIGUOUS && client.reports(0, 0, 0, false));
    CHECK(host.retire(2) == VCP_ABI_OK);

    VcpAbiTableV1 api{};
    CHECK(query(VCP_ABI_MAJOR, VCP_ABI_MINOR, &api, sizeof(api)) == VCP_ABI_OK);
    VcpAbiSubscribeV1 blocker{sizeof(blocker), 0, 3, VCP_ABI_RESTART, traffic, ignore, nullptr};
    VcpAbiSubscriptionV1 blockerToken{};
    CHECK(api.subscribe(&blocker, &blockerToken, sizeof(blockerToken)) == VCP_ABI_OK);
    CHECK(client.attach(query) == VCP_ABI_DUPLICATE);
    failRemoval = true;
    CHECK(client.attach(queryWithFault) == VCP_ABI_BUSY && !failRemoval);
    CHECK(api.unsubscribe(&blockerToken) == VCP_ABI_OK);
    CHECK(host.retire(3) == VCP_ABI_BUSY && client.attach(query) == VCP_ABI_BUSY);
    CHECK(host.publish(3, VCP_ABI_TICK, {1, 1}) == VCP_ABI_OK && client.reports(0, 0, 0, false));
    CHECK(client.detach() == VCP_ABI_OK);

    CHECK(client.attach(query) == VCP_ABI_OK && client.attach(query) == VCP_ABI_DUPLICATE);
    CHECK(host.retire(3) == VCP_ABI_BUSY);
    blocker.site = VCP_ABI_TICK;
    CHECK(api.subscribe(&blocker, &blockerToken, sizeof(blockerToken)) == VCP_ABI_DUPLICATE);
    unsigned maps = 0;
    const VcpAbiSubscribeV1 radar{sizeof(radar), 0, 3, VCP_ABI_RADAR_MAP,
                                   VCP_ABI_PROJECT_GPS, countMap, &maps};
    VcpAbiSubscriptionV1 radarToken{};
    CHECK(api.subscribe(&radar, &radarToken, sizeof(radarToken)) == VCP_ABI_OK);
    CHECK(host.publish(3, VCP_ABI_RADAR_MAP, {1, 1}) == VCP_ABI_OK && maps == 1);
    CHECK(client.reports(0, 0, 0, true));
    CHECK(host.publish(3, VCP_ABI_TICK, {1, 2}) == VCP_ABI_OK && client.reports(1, 2, 1, true));
    CHECK(host.publish(3, VCP_ABI_TICK, {1, 2}) == VCP_ABI_REJECTED && client.reports(1, 2, 1, true));
    CHECK(host.publish(3, VCP_ABI_RESTART, {2, 1}) == VCP_ABI_OK && client.reports(2, 0, 0, true));
    CHECK(host.publish(3, VCP_ABI_TICK, {1, 3}) == VCP_ABI_INVALID && client.reports(2, 0, 0, true));
    CHECK(host.publish(3, VCP_ABI_TICK, {2, 1}) == VCP_ABI_OK && client.reports(2, 1, 1, true));
    CHECK(api.unsubscribe(&radarToken) == VCP_ABI_OK);

    bytes[VCP_ABI_RADAR_MAP][0] = 0xA0;
    CHECK(host.publish(3, VCP_ABI_TICK, {2, 2}) == VCP_ABI_CONFLICT && client.reports(2, 1, 1, true));
    CHECK(client.detach() == VCP_ABI_OK && client.reports(0, 0, 0, false));
    CHECK(client.module.unload() && host.retire(3) == VCP_ABI_OK);
    CHECK(api.unsubscribe(&radarToken) == VCP_ABI_STALE);
    std::cout << "Traffic: identity, required restart, duplicate prevention, phase isolation and rollback passed\n";
    return true;
}

bool cycle(const wchar_t* path, uint64_t generation) {
    auto& host = gateway();
    const Sites expected{};
    SiteLedger ledger(expected, expected);
    Coordinator core(ledger, generation, 1, required);
    Client client;
    CHECK(core.start() == Result::Ok && host.mount(core) == VCP_ABI_OK);
    CHECK(client.load(path) && client.attach(VanillaPlus_QueryAbi) == VCP_ABI_OK);
    CHECK(host.publish(generation, VCP_ABI_TICK, {1, 1}) == VCP_ABI_OK && client.reports(1, 1, 1, true));
    CHECK(client.detach() == VCP_ABI_OK && client.module.unload());
    CHECK(host.publish(generation, VCP_ABI_TICK, {1, 2}) == VCP_ABI_OK);
    CHECK(host.retire(generation) == VCP_ABI_OK);
    return true;
}

bool repeat(const wchar_t* path) {
    CHECK(cycle(path, 4)); // Warm up loader bookkeeping before measuring handles.
    DWORD before{}, after{};
    CHECK(GetProcessHandleCount(GetCurrentProcess(), &before));
    for (uint64_t generation = 5; generation < 29; ++generation) CHECK(cycle(path, generation));
    CHECK(GetProcessHandleCount(GetCurrentProcess(), &after));
    CHECK(after <= before + 2);
    std::cout << "Traffic: 24 load/detach/unload cycles; handles " << before << " -> " << after << '\n';
    return true;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return EXIT_FAILURE;
    return scenario(argv[1]) && repeat(argv[1]) ? EXIT_SUCCESS : EXIT_FAILURE;
}

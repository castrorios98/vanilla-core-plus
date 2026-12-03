#include "consumer_profiles.hpp"
#include "coordinator.hpp"
#include "win32_module.hpp"

#include <psapi.h>
#include <chrono>
#include <cstdlib>
#include <iostream>

namespace {

using namespace vcp;
using namespace vcp::compat;
#define CHECK(condition) do { if (!(condition)) { std::cerr << "Line " << __LINE__ \
    << ": " << #condition << '\n'; return false; } } while (false)

struct DllConsumer {
    Win32Module module;
    VcpConsumerAttach attach{};
    VcpConsumerDetach detach{};
    VcpConsumerRead read{};

    bool load(const wchar_t* path) {
        if (!module.load(path)) return false;
        attach = module.exported<VcpConsumerAttach>("ConsumerAttach");
        detach = module.exported<VcpConsumerDetach>("ConsumerDetach");
        read = module.exported<VcpConsumerRead>("ConsumerRead");
        return attach && detach && read;
    }

    bool snapshot(VcpConsumerSnapshot& value) const {
        return read(&value, static_cast<uint32_t>(sizeof(value))) == VCP_COMPAT_OK;
    }

    bool release() {
        VcpConsumerSnapshot value{};
        return detach() == VCP_COMPAT_OK && snapshot(value) && !value.sites && module.unload();
    }
};

constexpr std::size_t consumerCount = consumerProfiles.size();
using Masks = std::array<uint32_t, consumerCount>;
using Clients = std::array<DllConsumer, consumerCount>;
constexpr Masks allMasks{processing, VCP_COMPAT_ALL_SITES, VCP_COMPAT_ALL_SITES,
                         processing, processing};
constexpr Masks noMapMasks{processing, processing | minimap, processing | minimap,
                           processing, processing};
constexpr Masks noRenderMasks{processing, processing, 0, processing, processing};

struct Host {
    Coordinator& provider;
    std::array<uint32_t, consumerCount> order{};
    std::size_t count{};
    uint32_t expectedSite{};
    Tick expectedTick{};
    bool wrongEvent{};
    bool refuseUnsubscribeOnce{};

    static uint32_t VCP_COMPAT_CALL subscribe(void* host, uint32_t site, uint32_t owner,
                                             VcpCompatCallback callback, void* client,
                                             VcpCompatToken* token) noexcept {
        return token && static_cast<Host*>(host)->provider.subscribe(site, owner, callback,
                                                                   client, *token) == Result::Ok
            ? VCP_COMPAT_OK : VCP_COMPAT_REJECTED;
    }

    static uint32_t VCP_COMPAT_CALL unsubscribe(void* host, VcpCompatToken token) noexcept {
        auto& self = *static_cast<Host*>(host);
        if (self.refuseUnsubscribeOnce) {
            self.refuseUnsubscribeOnce = false;
            return VCP_COMPAT_REJECTED;
        }
        return self.provider.unsubscribe(token) == Result::Ok ? VCP_COMPAT_OK : VCP_COMPAT_REJECTED;
    }

    static void VCP_COMPAT_CALL trace(void* host, uint32_t owner, uint32_t site,
                                      uint64_t epoch, uint64_t sequence) noexcept {
        auto& self = *static_cast<Host*>(host);
        if (site != self.expectedSite || epoch != self.expectedTick.epoch ||
            sequence != self.expectedTick.sequence) self.wrongEvent = true;
        if (self.count < self.order.size()) self.order[self.count] = owner;
        ++self.count;
    }

    VcpCompatApi api() noexcept { return provider.api(this, subscribe, unsubscribe, trace); }

    bool publish(uint32_t site, Tick tick, const Masks& masks, Result expected = Result::Ok) {
        count = 0;
        wrongEvent = false;
        expectedSite = site;
        expectedTick = tick;
        CHECK(provider.publish(site, tick) == expected);
        CHECK(!wrongEvent);
        if (expected != Result::Ok) return count == 0;
        std::size_t position = 0;
        for (std::size_t i = 0; i < masks.size(); ++i) {
            if (!(masks[i] & siteBit(site))) continue;
            CHECK(position < count && order[position++] == static_cast<uint32_t>(i + 1));
        }
        CHECK(count == position);
        return true;
    }
};

enum class Phase { Empty, Processed, Drawn, Restarted, DrawnWithoutState, Resumed };

bool checkState(const Clients& clients, const Masks& masks, Phase phase) {
    for (std::size_t i = 0; i < clients.size(); ++i) {
        VcpConsumerSnapshot value{};
        CHECK(clients[i].snapshot(value));
        CHECK(value.owner == i + 1 && value.sites == masks[i]);
        const bool processed = masks[i] && phase != Phase::Empty;
        const bool resumed = masks[i] && phase == Phase::Resumed;
        const bool restarted = masks[i] &&
            (phase == Phase::Restarted || phase == Phase::DrawnWithoutState || resumed);
        const uint32_t drawPasses = phase == Phase::Resumed ? 3u :
            (phase == Phase::DrawnWithoutState ? 2u :
            ((phase == Phase::Drawn || phase == Phase::Restarted) ? 1u : 0u));
        CHECK(value.epoch == (restarted ? 2u : (processed ? 1u : 0u)));
        CHECK(value.transient == (resumed ? 57u : (processed && !restarted ? 41u : 0u)));
        CHECK(value.ticks == (resumed ? 2u : (processed ? 1u : 0u)));
        CHECK(value.restarts == (restarted ? 1u : 0u));
        CHECK(value.mapCallbacks == ((masks[i] & map) ? drawPasses : 0u));
        CHECK(value.minimapCallbacks == ((masks[i] & minimap) ? drawPasses : 0u));
        const auto firstDraws = static_cast<uint32_t>((masks[i] & map) != 0) +
                                static_cast<uint32_t>((masks[i] & minimap) != 0);
        CHECK(value.draws == (resumed ? 2u * firstDraws : (drawPasses ? firstDraws : 0u)));
    }
    return true;
}

bool scenario(wchar_t** paths, uint32_t capabilities, const Masks& masks, bool reverse,
              uint64_t generation) {
    const Sites bytes{};
    SiteLedger ledger(bytes, bytes);
    Coordinator provider(ledger, generation, 1, capabilities);
    Host host{provider};
    CHECK(provider.start() == Result::Ok);
    const auto api = host.api();
    CHECK(discover(&api, nullptr, processing) == Discovery::Available);
    Clients clients;
    for (std::size_t n = 0; n < clients.size(); ++n) {
        const auto i = reverse ? clients.size() - 1 - n : n;
        auto& client = clients[i];
        CHECK(client.load(paths[i]));
        for (const auto& other : clients) {
            if (&client != &other) CHECK(client.module.handle() != other.module.handle());
        }
        CHECK(client.attach(nullptr, generation) == VCP_COMPAT_REJECTED);
        auto incompatible = api;
        --incompatible.version;
        CHECK(client.attach(&incompatible, generation) == VCP_COMPAT_REJECTED);
        incompatible = api;
        incompatible.size = 0;
        CHECK(client.attach(&incompatible, generation) == VCP_COMPAT_REJECTED);
        CHECK(client.attach(&api, generation + 1) == VCP_COMPAT_REJECTED);
        VcpConsumerSnapshot untouched{};
        CHECK(client.read(&untouched, 1) == VCP_COMPAT_REJECTED && !untouched.owner);
        const uint32_t expected = masks[i] ? VCP_COMPAT_OK : VCP_COMPAT_REJECTED;
        CHECK(client.attach(&api, generation) == expected);
        CHECK(client.attach(&api, generation) == VCP_COMPAT_REJECTED);
    }
    CHECK(checkState(clients, masks, Phase::Empty));
    CHECK(host.publish(VCP_COMPAT_TICK, {1, 41}, masks));
    CHECK(checkState(clients, masks, Phase::Processed));
    for (auto site : {VCP_COMPAT_RADAR_MAP, VCP_COMPAT_RADAR_MINIMAP}) {
        CHECK(host.publish(site, {1, 1}, masks, (capabilities & siteBit(site)) ?
                                               Result::Ok : Result::Invalid));
    }
    CHECK(checkState(clients, masks, Phase::Drawn));
    CHECK(host.publish(VCP_COMPAT_RESTART, {2, 1}, masks));
    CHECK(checkState(clients, masks, Phase::Restarted));
    CHECK(host.publish(VCP_COMPAT_TICK, {1, 42}, masks, Result::Invalid));
    for (auto site : {VCP_COMPAT_RADAR_MAP, VCP_COMPAT_RADAR_MINIMAP}) {
        CHECK(host.publish(site, {2, 1}, masks, (capabilities & siteBit(site)) ?
                                               Result::Ok : Result::Invalid));
    }
    CHECK(checkState(clients, masks, Phase::DrawnWithoutState));
    CHECK(host.publish(VCP_COMPAT_TICK, {2, 57}, masks));
    for (auto site : {VCP_COMPAT_RADAR_MAP, VCP_COMPAT_RADAR_MINIMAP}) {
        CHECK(host.publish(site, {2, 2}, masks, (capabilities & siteBit(site)) ?
                                               Result::Ok : Result::Invalid));
    }
    CHECK(checkState(clients, masks, Phase::Resumed));
    CHECK(provider.close() == Result::Busy);
    for (auto& client : clients) CHECK(client.release());
    CHECK(host.publish(VCP_COMPAT_TICK, {2, 58}, Masks{}));
    CHECK(provider.close() == Result::Ok);
    return true;
}

void VCP_COMPAT_CALL ignore(void*, uint32_t, uint64_t, uint64_t) noexcept {}

bool rollbackAndReplacement(const wchar_t* path) {
    const Sites bytes{};
    SiteLedger ledger(bytes, bytes);
    Coordinator first(ledger, 1, 1), second(ledger, 2, 1);
    Host oldHost{first}, newHost{second};
    DllConsumer client;
    CHECK(client.load(path) && first.start() == Result::Ok);
    const auto oldApi = oldHost.api();
    VcpCompatToken blocker{};
    CHECK(first.subscribe(VCP_COMPAT_RESTART, 1, ignore, nullptr, blocker) == Result::Ok);
    oldHost.refuseUnsubscribeOnce = true;
    CHECK(client.attach(&oldApi, 1) == VCP_COMPAT_REJECTED);
    VcpConsumerSnapshot value{};
    CHECK(client.snapshot(value) && value.sites == siteBit(VCP_COMPAT_TICK));
    CHECK(oldHost.publish(VCP_COMPAT_TICK, {1, 1}, Masks{}));
    CHECK(client.snapshot(value) && !value.transient && !value.ticks);
    CHECK(first.close() == Result::Busy && client.attach(&oldApi, 1) == VCP_COMPAT_REJECTED);
    CHECK(client.detach() == VCP_COMPAT_OK);
    CHECK(client.snapshot(value) && !value.sites);
    CHECK(first.unsubscribe(blocker) == Result::Ok);
    CHECK(client.attach(&oldApi, 1) == VCP_COMPAT_OK);
    CHECK(client.detach() == VCP_COMPAT_OK && first.close() == Result::Ok);

    CHECK(second.start() == Result::Ok);
    const auto currentApi = newHost.api();
    CHECK(client.attach(&oldApi, currentApi.generation) == VCP_COMPAT_REJECTED);
    CHECK(client.attach(&currentApi, currentApi.generation) == VCP_COMPAT_OK);
    CHECK(newHost.publish(VCP_COMPAT_TICK, {1, 1}, Masks{processing}));
    CHECK(client.release() && second.close() == Result::Ok);
    return true;
}

struct Resources {
    DWORD handles{};
    SIZE_T privateBytes{};
    SIZE_T workingSet{};
    SIZE_T peakCommit{};
};

bool sample(Resources& result) noexcept {
    PROCESS_MEMORY_COUNTERS_EX memory{};
    memory.cb = sizeof(memory);
    const auto process = GetCurrentProcess();
    if (!GetProcessHandleCount(process, &result.handles) ||
        !K32GetProcessMemoryInfo(process, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),
                                 memory.cb)) return false;
    result.privateBytes = memory.PrivateUsage;
    result.workingSet = memory.WorkingSetSize;
    result.peakCommit = memory.PeakPagefileUsage;
    return true;
}

bool resourceRegression(wchar_t** paths) {
    constexpr unsigned perWindow = 12;
    std::array<Resources, 4> observations{};
    std::array<long long, 4> elapsed{};
    uint64_t generation = 100;
    for (std::size_t window = 0; window < observations.size(); ++window) {
        const auto start = std::chrono::steady_clock::now();
        for (unsigned pass = 0; pass < perWindow; ++pass) {
            const bool reverse = pass % 2 != 0;
            CHECK(scenario(paths, reverse ? processing | minimap : VCP_COMPAT_ALL_SITES,
                           reverse ? noMapMasks : allMasks, reverse, generation++));
        }
        CHECK(sample(observations[window]));
        elapsed[window] = std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - start).count();
    }
    // Sample after detaching/unloading every DLL. Window zero warms caches.
    for (std::size_t i = 0; i < observations.size(); ++i) {
        const auto& result = observations[i];
        std::cout << "window=" << i << " cycles=" << perWindow << " handles=" << result.handles
                  << " private=" << result.privateBytes << " working_set=" << result.workingSet
                  << " peak_commit=" << result.peakCommit << " wall_us=" << elapsed[i] << '\n';
    }
    for (const auto& result : observations) CHECK(result.handles <= observations.front().handles);
    return true;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    static_assert(sizeof(void*) == 4);
    if (argc != static_cast<int>(consumerCount + 1)) return EXIT_FAILURE;
    auto paths = argv + 1;
    if (!scenario(paths, VCP_COMPAT_ALL_SITES, allMasks, false, 1) ||
        !scenario(paths, VCP_COMPAT_ALL_SITES, allMasks, true, 2) ||
        !scenario(paths, processing | minimap, noMapMasks, true, 3) ||
        !scenario(paths, processing, noRenderMasks, false, 4) ||
        !rollbackAndReplacement(paths[0]) || !resourceRegression(paths)) {
        return EXIT_FAILURE;
    }
    std::cout << "Five consumers: both orders, capability subsets, phases, restart, "
                 "rollback and replacement passed\n";
    return EXIT_SUCCESS;
}

#include "coordinator.hpp"

#include <Windows.h>

#include <cstdlib>
#include <cstring>
#include <iostream>

namespace {

using namespace vcp;
using namespace vcp::compat;
#define CHECK(condition) do { if (!(condition)) { std::cerr << "Line " << __LINE__ \
    << ": " << #condition << '\n'; return false; } } while (false)

template<class Function>
Function exported(HMODULE module, const char* name) noexcept {
    const auto address = GetProcAddress(module, name);
    Function function{};
    static_assert(sizeof(function) == sizeof(address));
    std::memcpy(&function, &address, sizeof(function));
    return function;
}

struct DllClient {
    HMODULE module{};
    VcpCompatAttach attach{};
    VcpCompatDetach detach{};

    bool load(const wchar_t* path) {
        module = LoadLibraryExW(path, nullptr,
                               LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module) return false;
        attach = exported<VcpCompatAttach>(module, "CompatAttach");
        detach = exported<VcpCompatDetach>(module, "CompatDetach");
        return attach && detach;
    }

    bool unload() {
        const auto before = module;
        if (!FreeLibrary(before)) return false;
        *this = {};
        MEMORY_BASIC_INFORMATION mapping{};
        return VirtualQuery(before, &mapping, sizeof(mapping)) != 0 &&
               !(mapping.AllocationBase == before && mapping.Type == MEM_IMAGE);
    }
};

struct Event {
    std::uint32_t owner;
    std::uint32_t site;
    Tick tick;
};

struct Host {
    static constexpr std::uint64_t generation = 1;
    Sites bytes{};
    SiteLedger ledger{bytes, Sites{}};
    Coordinator coordinator{ledger, generation, 1};
    std::array<Event, 64> events{};
    std::size_t eventCount{};
    std::array<unsigned, VCP_COMPAT_SITE_COUNT> nativeCalls{};

    static uint32_t VCP_COMPAT_CALL subscribe(void* host, uint32_t site, uint32_t owner,
                                             VcpCompatCallback callback, void* context,
                                             VcpCompatToken* token) noexcept {
        auto& self = *static_cast<Host*>(host);
        return token && self.coordinator.subscribe(site, owner, callback, context, *token) ==
                            Result::Ok ? VCP_COMPAT_OK : VCP_COMPAT_REJECTED;
    }

    static uint32_t VCP_COMPAT_CALL unsubscribe(void* host, VcpCompatToken token) noexcept {
        return static_cast<Host*>(host)->coordinator.unsubscribe(token) == Result::Ok
            ? VCP_COMPAT_OK : VCP_COMPAT_REJECTED;
    }

    static void VCP_COMPAT_CALL trace(void* host, uint32_t owner, uint32_t site,
                                      uint64_t epoch, uint64_t sequence) noexcept {
        auto& self = *static_cast<Host*>(host);
        if (self.eventCount < self.events.size()) {
            self.events[self.eventCount] = {owner, site, {epoch, sequence}};
        }
        ++self.eventCount;
    }

    Result run(std::uint32_t site, Tick tick, const VcpCompatApi* first,
               const VcpCompatApi* second = nullptr) {
        if (site >= nativeCalls.size()) return Result::Invalid;
        // Simulated native pass-through: exactly one call before optional delivery.
        ++nativeCalls[site];
        if (discover(first, second) != Discovery::Available) return Result::NotActive;
        const auto* selected = first ? first : second;
        if (selected->host != this || selected->generation != generation) {
            return Result::NotActive;
        }
        return coordinator.publish(site, tick);
    }

    bool eventAt(std::size_t index, std::uint32_t owner, std::uint32_t site, Tick tick) const {
        const auto& event = events.at(index);
        return index < eventCount && event.owner == owner && event.site == site &&
               event.tick.epoch == tick.epoch && event.tick.sequence == tick.sequence;
    }

    bool pair(std::uint32_t site, Tick tick, const VcpCompatApi& api) {
        const auto first = eventCount;
        const auto native = nativeCalls.at(site);
        CHECK(run(site, tick, &api) == Result::Ok);
        CHECK(nativeCalls.at(site) == native + 1 && eventCount == first + 2);
        CHECK(eventAt(first, 10, site, tick) && eventAt(first + 1, 20, site, tick));
        return true;
    }
};

bool scenario(const wchar_t* pathA, const wchar_t* pathB, bool reverse) {
    Host host;
    DllClient a, b;
    auto& first = reverse ? b : a;
    auto& second = reverse ? a : b;
    const uint32_t firstOwner = reverse ? 10 : 20;
    const uint32_t secondOwner = reverse ? 20 : 10;
    CHECK(first.load(reverse ? pathB : pathA) && second.load(reverse ? pathA : pathB));
    CHECK(a.module != b.module);
    CHECK(a.attach(nullptr, 20, VCP_COMPAT_TICK) == VCP_COMPAT_REJECTED);
    CHECK(host.run(VCP_COMPAT_TICK, {1, 1}, nullptr) == Result::NotActive);
    CHECK(host.nativeCalls[VCP_COMPAT_TICK] == 1 && host.eventCount == 0);
    CHECK(host.coordinator.start() == Result::Ok);
    const auto api = host.coordinator.api(&host, Host::subscribe, Host::unsubscribe, Host::trace);
    auto malformed = api;
    malformed.version = 2;
    CHECK(discover(&malformed) == Discovery::Incompatible);
    CHECK(a.attach(&malformed, 20, VCP_COMPAT_TICK) == VCP_COMPAT_REJECTED);
    malformed = api;
    malformed.size = 0;
    CHECK(discover(&malformed) == Discovery::Incompatible);
    malformed = api;
    malformed.sites &= ~static_cast<uint32_t>(1u << VCP_COMPAT_RESTART);
    CHECK(discover(&malformed) == Discovery::Incompatible);
    const auto secondCandidate = api;
    CHECK(discover(&api, &secondCandidate) == Discovery::Ambiguous);
    CHECK(host.run(VCP_COMPAT_TICK, {1, 1}, &api, &secondCandidate) == Result::NotActive);
    CHECK(host.run(VCP_COMPAT_TICK, {1, 1}, &malformed) == Result::NotActive);
    auto foreignProvider = api;
    ++foreignProvider.generation;
    CHECK(host.run(VCP_COMPAT_TICK, {1, 1}, &foreignProvider) == Result::NotActive);
    CHECK(host.nativeCalls[VCP_COMPAT_TICK] == 4 && host.eventCount == 0);

    uint32_t offThread = VCP_COMPAT_OK;
    std::thread foreignAttach([&] { offThread = a.attach(&api, 20, VCP_COMPAT_TICK); });
    foreignAttach.join();
    CHECK(offThread == VCP_COMPAT_REJECTED);
    for (uint32_t site = 0; site < VCP_COMPAT_SITE_COUNT; ++site) {
        CHECK(first.attach(&api, firstOwner, site) == VCP_COMPAT_OK);
        CHECK(second.attach(&api, firstOwner, site) == VCP_COMPAT_REJECTED);
        CHECK(second.attach(&api, secondOwner, site) == VCP_COMPAT_OK);
    }
    CHECK(host.pair(VCP_COMPAT_TICK, {1, 1}, api));
    CHECK(host.pair(VCP_COMPAT_RADAR_MAP, {1, 1}, api));
    CHECK(host.pair(VCP_COMPAT_RADAR_MINIMAP, {1, 1}, api));
    CHECK(host.pair(VCP_COMPAT_RESTART, {2, 1}, api));
    CHECK(host.run(VCP_COMPAT_RADAR_MAP, {1, 2}, &api) == Result::Invalid);
    CHECK(host.pair(VCP_COMPAT_TICK, {2, 1}, api));
    CHECK(host.coordinator.close() == Result::Busy);

    offThread = VCP_COMPAT_OK;
    std::thread foreignThread([&] { offThread = a.detach(VCP_COMPAT_TICK); });
    foreignThread.join();
    CHECK(offThread == VCP_COMPAT_REJECTED);
    CHECK(host.pair(VCP_COMPAT_TICK, {2, 2}, api));
    for (uint32_t site = 0; site < VCP_COMPAT_SITE_COUNT; ++site) {
        CHECK(a.detach(site) == VCP_COMPAT_OK);
    }
    CHECK(a.unload());
    const auto before = host.eventCount;
    CHECK(host.run(VCP_COMPAT_TICK, {2, 3}, &api) == Result::Ok);
    CHECK(host.eventCount == before + 1 && host.eventAt(before, 10, VCP_COMPAT_TICK, {2, 3}));
    CHECK(a.load(pathA) && a.attach(&api, 20, VCP_COMPAT_TICK) == VCP_COMPAT_OK);
    CHECK(host.pair(VCP_COMPAT_TICK, {2, 4}, api));

    host.bytes[VCP_COMPAT_RADAR_MAP][0] = 0xA5;
    const auto foreign = host.bytes;
    const auto count = host.eventCount;
    const auto native = host.nativeCalls[VCP_COMPAT_TICK];
    CHECK(host.run(VCP_COMPAT_TICK, {2, 5}, &api) == Result::Conflict);
    CHECK(host.eventCount == count && host.nativeCalls[VCP_COMPAT_TICK] == native + 1);
    CHECK(a.attach(&api, 20, VCP_COMPAT_RADAR_MAP) == VCP_COMPAT_REJECTED);
    CHECK(a.detach(VCP_COMPAT_TICK) == VCP_COMPAT_OK && a.unload());
    for (uint32_t site = 0; site < VCP_COMPAT_SITE_COUNT; ++site) {
        CHECK(b.detach(site) == VCP_COMPAT_OK);
    }
    CHECK(b.unload() && host.coordinator.close() == Result::Ok && host.bytes == foreign);
    CHECK(host.run(VCP_COMPAT_TICK, {2, 6}, nullptr) == Result::NotActive);
    CHECK(host.eventCount == count && host.nativeCalls[VCP_COMPAT_TICK] == native + 2);
    std::cout << (reverse ? "B then A" : "A then B")
              << ": tick, both overlays, restart, fallback and safe unload passed\n";
    return true;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    static_assert(sizeof(void*) == 4);
    if (argc != 3) return EXIT_FAILURE;
    return scenario(argv[1], argv[2], false) && scenario(argv[1], argv[2], true)
        ? EXIT_SUCCESS : EXIT_FAILURE;
}

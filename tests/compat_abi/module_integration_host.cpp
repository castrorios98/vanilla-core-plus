#include "gateway.hpp"

#include "traffic/src/core/geometric_candidate.hpp"
#include "gps/GPS_Vanilla_Plus_U8/src/util/LineGeometry.h"
#include "gas/src/AdaptiveFuel.h"

#include <Windows.h>

#include <array>
#include <cstdlib>
#include <iostream>
#include <new>

namespace {

thread_local bool watchAllocations{};
thread_local unsigned allocations{};

void countAllocation() noexcept {
    if (watchAllocations) ++allocations;
}

} // namespace

void* operator new(std::size_t size) {
    countAllocation();
    if (auto* memory = std::malloc(size ? size : 1)) return memory;
    throw std::bad_alloc{};
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete[](void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, std::size_t) noexcept { std::free(memory); }
void operator delete[](void* memory, std::size_t) noexcept { std::free(memory); }

void* operator new(std::size_t size, std::align_val_t alignment) {
    countAllocation();
    if (auto* memory = _aligned_malloc(size ? size : 1, static_cast<std::size_t>(alignment))) return memory;
    throw std::bad_alloc{};
}
void* operator new[](std::size_t size, std::align_val_t alignment) {
    return ::operator new(size, alignment);
}
void operator delete(void* memory, std::align_val_t) noexcept { _aligned_free(memory); }
void operator delete[](void* memory, std::align_val_t) noexcept { _aligned_free(memory); }
void operator delete(void* memory, std::size_t, std::align_val_t) noexcept { _aligned_free(memory); }
void operator delete[](void* memory, std::size_t, std::align_val_t) noexcept { _aligned_free(memory); }

namespace {

using namespace vcp::compat;
using namespace vcp::compat::abi;
constexpr uint32_t processing = VCP_ABI_CAP_TICK | VCP_ABI_CAP_RESTART;

#define CHECK(condition) do { if (!(condition)) { std::cerr << "Line " << __LINE__ \
    << ": " << #condition << '\n'; return false; } } while (false)

// Owner-thread-only link. The host supplies a known resident Query and chooses
// the path between dispatches. Standalone is an explicit call, never a hook.
class ModuleLink final {
public:
    ModuleLink(uint32_t id, uint32_t mask, VcpAbiCallbackV1 apply, void* context) noexcept
        : id_(id), mask_(mask), apply_(apply), context_(context) {}
    ModuleLink(const ModuleLink&) = delete;
    ModuleLink& operator=(const ModuleLink&) = delete;

    VcpAbiResult attach(VcpAbiQuery query) noexcept {
        if (active_ || unsubscribe_) return VCP_ABI_BUSY;
        if (!query) return VCP_ABI_ABSENT;
        VcpAbiTableV1_1 api{};
        const auto queried = query(VCP_ABI_MAJOR, VCP_ABI_MINOR_PROJECT_ID, &api.v1, sizeof(api));
        if (queried != VCP_ABI_OK) return queried;
        if (api.v1.major != VCP_ABI_MAJOR || api.v1.minor < VCP_ABI_MINOR_PROJECT_ID) return VCP_ABI_VERSION;
        if (api.v1.struct_size < sizeof(api) || api.v1.reserved || !api.discover_project ||
            !api.v1.subscribe || !api.v1.unsubscribe) return VCP_ABI_INVALID;
        VcpAbiProviderV1 provider{};
        const auto found = api.discover_project(VCP_ABI_PROJECT_CORE_PLUS, mask_, 0,
                                                &provider, sizeof(provider));
        if (found != VCP_ABI_OK) return found;
        if (provider.struct_size < sizeof(provider) || provider.reserved ||
            !provider.generation || provider.generation == UINT64_MAX) return VCP_ABI_INVALID;
        if ((provider.negotiated & provider.capabilities & mask_) != mask_) return VCP_ABI_UNSUPPORTED;
        unsubscribe_ = api.v1.unsubscribe;
        for (uint32_t site = 0; site < VCP_ABI_SITE_COUNT; ++site) {
            if (!(mask_ & (1u << site))) continue;
            const VcpAbiSubscribeV1 request{sizeof(request), 0, provider.generation, site,
                                           id_, receive, this};
            auto& token = tokens_[site];
            const auto added = api.v1.subscribe(&request, &token, sizeof(token));
            if (added != VCP_ABI_OK) {
                const auto rollback = detach();
                return rollback == VCP_ABI_OK ? added : rollback;
            }
        }
        active_ = true;
        return VCP_ABI_OK;
    }

    VcpAbiResult detach() noexcept {
        active_ = false;
        VcpAbiResult failure = VCP_ABI_OK;
        for (auto& token : tokens_) {
            if (!token.serial) continue;
            const auto removed = unsubscribe_(&token);
            if (removed == VCP_ABI_OK) token = {};
            else if (failure == VCP_ABI_OK) failure = removed;
        }
        if (failure == VCP_ABI_OK) unsubscribe_ = nullptr;
        return failure;
    }

    bool standalone(const VcpAbiEventV1& event) noexcept {
        if (unsubscribe_ || event.site >= VCP_ABI_SITE_COUNT || !(mask_ & (1u << event.site))) return false;
        apply_(context_, &event);
        return true;
    }

    uint32_t mask() const noexcept { return mask_; }

private:
    static void VCP_ABI_CALL receive(void* data, const VcpAbiEventV1* event) noexcept {
        auto& link = *static_cast<ModuleLink*>(data);
        if (link.active_ && event->struct_size >= sizeof(*event)) link.apply_(link.context_, event);
    }

    const uint32_t id_;
    const uint32_t mask_;
    const VcpAbiCallbackV1 apply_;
    void* const context_;
    std::array<VcpAbiSubscriptionV1, VCP_ABI_SITE_COUNT> tokens_{};
    VcpAbiUnregisterV1 unsubscribe_{};
    bool active_{};
};

struct Traffic {
    double gap{};
    unsigned ticks{}, restarts{};

    static void VCP_ABI_CALL onEvent(void* data, const VcpAbiEventV1* event) noexcept {
        auto& self = *static_cast<Traffic*>(data);
        if (event->site == VCP_ABI_RESTART) {
            self.gap = 0;
            ++self.restarts;
        } else {
            const traffic::RoadPose ego{0, 0, 0, 1, 0, 2, 1}, candidate{12, 0, 0, 1, 0, 2, 1};
            const auto result = traffic::geometricCandidate(ego, candidate);
            self.gap = result ? result->estimatedGap : -1;
            ++self.ticks;
        }
    }
};

struct Gps {
    struct Point { float x, y; };
    struct Segment { Point start, end; };
    struct Route { Segment map, minimap; };
    const Route input{{{-20, 50}, {120, 50}}, {{-2, 0}, {2, 0}}};
    Route ready{};
    Segment map{}, minimap{};
    bool hasRoute{}, mapVisible{}, minimapVisible{};
    unsigned ticks{}, maps{}, minimaps{}, restarts{};

    static void VCP_ABI_CALL onEvent(void* data, const VcpAbiEventV1* event) noexcept {
        auto& self = *static_cast<Gps*>(data);
        switch (event->site) {
        case VCP_ABI_TICK:
            self.ready = self.input;
            self.hasRoute = true;
            ++self.ticks;
            break;
        case VCP_ABI_RADAR_MAP:
            if (!self.hasRoute) break;
            self.map = self.ready.map;
            self.mapVisible = util::clipRect(self.map.start, self.map.end, 0.f, 0.f, 100.f, 100.f);
            ++self.maps;
            break;
        case VCP_ABI_RADAR_MINIMAP:
            if (!self.hasRoute) break;
            self.minimap = self.ready.minimap;
            self.minimapVisible = util::clipCircle(self.minimap.start, self.minimap.end, .9f);
            ++self.minimaps;
            break;
        case VCP_ABI_RESTART:
            self.ready = {};
            self.map = self.minimap = {};
            self.hasRoute = self.mapVisible = self.minimapVisible = false;
            ++self.restarts;
            break;
        }
    }
};

struct Gas {
    const float capacity = vgs::profile(411).capacity;
    const vgs::AdaptiveFuelProfile profile = vgs::adaptiveFuelProfile(411);
    float predicted{};
    unsigned ticks{}, restarts{};

    static void VCP_ABI_CALL onEvent(void* data, const VcpAbiEventV1* event) noexcept {
        auto& self = *static_cast<Gas*>(data);
        if (event->site == VCP_ABI_RESTART) {
            self.predicted = 0;
            ++self.restarts;
        } else {
            self.predicted = vgs::consumeAdaptive(25.f, self.capacity, self.profile, true, .3f, 18.f,
                                                   1.f / 30.f, 1.f, 0.f, 0.f, 1000.f);
            ++self.ticks;
        }
    }
};

struct AllocationWindow {
    AllocationWindow() noexcept { allocations = 0; watchAllocations = true; }
    ~AllocationWindow() { watchAllocations = false; }
};

bool allocationControl() {
    AllocationWindow watch;
    void* memory = ::operator new(16);
    ::operator delete(memory);
    return allocations == 1;
}

bool drive(Gateway& host, uint64_t generation, const std::array<ModuleLink*, 3>& links,
           const std::array<VcpAbiResult, 3>& status,
           uint32_t site, uint64_t epoch, uint64_t sequence) {
    const VcpAbiEventV1 event{sizeof(event), site, epoch, sequence};
    const auto bit = 1u << site;
    bool connected = false;
    for (std::size_t i = 0; i < links.size(); ++i) {
        // Attempt the existing standalone path even when connected. It must
        // stay suppressed while Core owns delivery for that module.
        const bool usesSite = (links[i]->mask() & bit) != 0;
        const bool autonomous = usesSite && status[i] != VCP_ABI_OK;
        CHECK(links[i]->standalone(event) == autonomous);
        connected |= usesSite && status[i] == VCP_ABI_OK;
    }
    if (connected) {
        CHECK(host.publish(generation, site, {epoch, sequence}) == VCP_ABI_OK);
    }
    return true;
}

bool scenario(const char* label, uint64_t generation, uint32_t providerMask,
              const std::array<VcpAbiResult, 3>& status, VcpAbiQuery query = VanillaPlus_QueryAbi) {
    auto& host = gateway();
    const Sites bytes{};
    SiteLedger ledger(bytes, bytes);
    Coordinator provider(ledger, generation, 1, providerMask);
    if (generation) CHECK(provider.start() == Result::Ok && host.mount(provider) == VCP_ABI_OK);

    Traffic traffic;
    Gps gps;
    Gas gas;
    ModuleLink trafficLink(VCP_ABI_PROJECT_TRAFFIC_AI, processing, Traffic::onEvent, &traffic);
    ModuleLink gpsLink(VCP_ABI_PROJECT_GPS, VCP_ABI_CAP_ALL_V1, Gps::onEvent, &gps);
    ModuleLink gasLink(VCP_ABI_PROJECT_GAS_STATION, processing, Gas::onEvent, &gas);
    const std::array links{&trafficLink, &gpsLink, &gasLink};
    for (std::size_t i = 0; i < links.size(); ++i) CHECK(links[i]->attach(query) == status[i]);

    auto deliver = [&](uint32_t site, uint64_t epoch, uint64_t sequence) {
        return drive(host, generation, links, status, site, epoch, sequence);
    };
    CHECK(deliver(VCP_ABI_TICK, 1, 1));
    CHECK(deliver(VCP_ABI_RADAR_MAP, 1, 1) && deliver(VCP_ABI_RADAR_MINIMAP, 1, 1));
    CHECK(traffic.ticks == 1 && gas.ticks == 1 && gps.ticks == 1);
    CHECK(gps.maps == 1 && gps.minimaps == 1 && gps.mapVisible && gps.minimapVisible);

    CHECK(deliver(VCP_ABI_RESTART, 2, 1));
    CHECK(traffic.restarts == 1 && gas.restarts == 1 && gps.restarts == 1);
    CHECK(traffic.gap == 0 && gas.predicted == 0 && !gps.hasRoute && !gps.mapVisible && !gps.minimapVisible);
    CHECK(deliver(VCP_ABI_RADAR_MAP, 2, 1) && deliver(VCP_ABI_RADAR_MINIMAP, 2, 1));
    CHECK(gps.maps == 1 && gps.minimaps == 1); // No geometry until new processing.

    constexpr unsigned frames = 600;
    IO_COUNTERS before{}, after{};
    const HANDLE process = GetCurrentProcess();
    CHECK(GetProcessIoCounters(process, &before));
    {
        AllocationWindow watch;
        for (unsigned frame = 1; frame <= frames; ++frame) {
            CHECK(deliver(VCP_ABI_TICK, 2, frame));
            CHECK(deliver(VCP_ABI_RADAR_MAP, 2, frame + 1));
            CHECK(deliver(VCP_ABI_RADAR_MINIMAP, 2, frame + 1));
        }
        CHECK(allocations == 0);
    }
    CHECK(GetProcessIoCounters(process, &after));
    CHECK(after.ReadOperationCount == before.ReadOperationCount &&
          after.WriteOperationCount == before.WriteOperationCount &&
          after.ReadTransferCount == before.ReadTransferCount &&
          after.WriteTransferCount == before.WriteTransferCount);
    CHECK(traffic.ticks == frames + 1 && gas.ticks == frames + 1 && gps.ticks == frames + 1);
    CHECK(gps.maps == frames + 1 && gps.minimaps == frames + 1);
    CHECK(traffic.gap == 8 && gas.predicted > 24.f && gas.predicted < 25.f);
    CHECK(gps.mapVisible && std::abs(gps.map.start.x) < .001f &&
          std::abs(gps.map.end.x - 100.f) < .001f);
    CHECK(gps.minimapVisible && std::abs(gps.minimap.start.x + .9f) < .001f &&
          std::abs(gps.minimap.end.x - .9f) < .001f);

    for (auto* link : links) CHECK(link->detach() == VCP_ABI_OK);
    if (generation) CHECK(host.retire(generation) == VCP_ABI_OK);
    std::cout << label << ": " << frames << " frames, one calculation per phase, "
              << allocations << " C++ allocations, 0 process read/write operations\n";
    return true;
}

VcpAbiResult VCP_ABI_CALL legacyOnly(uint32_t major, uint32_t minor, VcpAbiTableV1* out,
                                    uint32_t size) noexcept {
    if (minor > VCP_ABI_MINOR) return VCP_ABI_VERSION;
    return VanillaPlus_QueryAbi(major, minor, out, size);
}

} // namespace

int main() {
    constexpr auto all = VCP_ABI_CAP_ALL_V1;
    return allocationControl() &&
           scenario("Core absent", 0, 0, {VCP_ABI_ABSENT, VCP_ABI_ABSENT, VCP_ABI_ABSENT}) &&
           scenario("Core incompatible ABI", 1, all, {VCP_ABI_VERSION, VCP_ABI_VERSION, VCP_ABI_VERSION},
                    legacyOnly) &&
           scenario("Core lacks restart", 2, VCP_ABI_CAP_TICK,
                    {VCP_ABI_UNSUPPORTED, VCP_ABI_UNSUPPORTED, VCP_ABI_UNSUPPORTED}) &&
           scenario("Core without radar", 3, processing, {VCP_ABI_OK, VCP_ABI_UNSUPPORTED, VCP_ABI_OK}) &&
           scenario("Core present", 4, all, {VCP_ABI_OK, VCP_ABI_OK, VCP_ABI_OK})
           ? EXIT_SUCCESS : EXIT_FAILURE;
}

#include "consumer_profiles.hpp"

namespace {

using namespace vcp::compat;
static_assert(VCP_PROFILE_ID >= 1 && VCP_PROFILE_ID <= consumerProfiles.size());
constexpr uint32_t owner = VCP_PROFILE_ID;
constexpr auto profile = consumerProfiles[owner - 1];

struct Adapter {
    VcpCompatApi api{};
    std::array<VcpCompatToken, VCP_COMPAT_SITE_COUNT> tokens{};
    VcpConsumerSnapshot snapshot{owner, 0, 0, 0, 0, 0, 0, 0, 0};
    bool connected{};
};

Adapter adapter;

void VCP_COMPAT_CALL receive(void*, uint32_t site, uint64_t epoch, uint64_t sequence) noexcept {
    if (!adapter.connected) return;
    auto& current = adapter.snapshot;
    switch (site) {
    case VCP_COMPAT_TICK:
        current.epoch = epoch;
        current.transient = sequence; // synthetic observation, intent, route or service stamp
        ++current.ticks;
        break;
    case VCP_COMPAT_RESTART:
        current.epoch = epoch;
        current.transient = 0;
        ++current.restarts;
        break;
    case VCP_COMPAT_RADAR_MAP:
    case VCP_COMPAT_RADAR_MINIMAP:
        if (site == VCP_COMPAT_RADAR_MAP) ++current.mapCallbacks;
        else ++current.minimapCallbacks;
        if (current.epoch == epoch && current.transient) ++current.draws;
        break;
    default:
        return;
    }
    adapter.api.trace(adapter.api.host, owner, site, epoch, sequence);
}

uint32_t detach() noexcept {
    adapter.connected = false;
    for (uint32_t site = 0; site < VCP_COMPAT_SITE_COUNT; ++site) {
        const auto token = adapter.tokens[site];
        if (token.serial &&
            adapter.api.unsubscribe(adapter.api.host, token) == VCP_COMPAT_OK) {
            adapter.tokens[site] = {};
            adapter.snapshot.sites &= ~siteBit(site);
        }
    }
    if (adapter.snapshot.sites) return VCP_COMPAT_REJECTED;
    adapter = {};
    return VCP_COMPAT_OK;
}

} // namespace

extern "C" uint32_t VCP_COMPAT_CALL ConsumerAttach(const VcpCompatApi* api,
                                                   uint64_t generation) {
    if (adapter.snapshot.sites || !generation ||
        !vcpCompatApiUsableFor(api, profile.required) || api->generation != generation) {
        return VCP_COMPAT_REJECTED;
    }
    adapter.api = *api;
    const auto sites = profile.required | (api->sites & profile.optional);
    for (uint32_t site = 0; site < VCP_COMPAT_SITE_COUNT; ++site) {
        if (!(sites & siteBit(site))) continue;
        if (api->subscribe(api->host, site, owner, receive, nullptr, &adapter.tokens[site]) !=
                VCP_COMPAT_OK) {
            detach(); // If rollback is refused, retain those tokens for explicit retry.
            return VCP_COMPAT_REJECTED;
        }
        adapter.snapshot.sites |= siteBit(site);
    }
    adapter.connected = true;
    return VCP_COMPAT_OK;
}

extern "C" uint32_t VCP_COMPAT_CALL ConsumerDetach() {
    return detach();
}

extern "C" uint32_t VCP_COMPAT_CALL ConsumerRead(VcpConsumerSnapshot* output, uint32_t size) {
    if (!output || size < sizeof(*output)) return VCP_COMPAT_REJECTED;
    *output = adapter.snapshot;
    return VCP_COMPAT_OK;
}

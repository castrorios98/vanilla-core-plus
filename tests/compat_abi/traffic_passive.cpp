#include "traffic_passive.hpp"

#include <array>

namespace {

constexpr uint32_t required = VCP_ABI_CAP_TICK | VCP_ABI_CAP_RESTART;
constexpr std::array<uint32_t, 2> sites{VCP_ABI_TICK, VCP_ABI_RESTART};
std::array<VcpAbiSubscriptionV1, sites.size()> tokens{};
VcpAbiUnregisterV1 unsubscribe{};
TrafficPassiveSnapshot state{};

void VCP_ABI_CALL observe(void* userdata, const VcpAbiEventV1* event) noexcept {
    auto& sample = *static_cast<TrafficPassiveSnapshot*>(userdata);
    if (!sample.active || event->struct_size < sizeof(*event)) return;
    if (event->site == VCP_ABI_RESTART) {
        if (event->epoch > sample.epoch) sample = {event->epoch, 0, 0, 1};
        return;
    }
    if (event->site != VCP_ABI_TICK || !event->epoch ||
        (sample.epoch && event->epoch != sample.epoch) || event->sequence <= sample.last_tick) return;
    sample.epoch = event->epoch;
    sample.last_tick = event->sequence;
    if (sample.ticks != UINT64_MAX) ++sample.ticks;
}

VcpAbiResult detach() noexcept {
    state = {};
    VcpAbiResult failure = VCP_ABI_OK;
    for (auto& token : tokens) {
        if (!token.serial) continue;
        const auto result = unsubscribe(&token);
        if (result == VCP_ABI_OK) token = {};
        else if (failure == VCP_ABI_OK) failure = result;
    }
    if (failure == VCP_ABI_OK) unsubscribe = nullptr;
    return failure;
}

} // namespace

extern "C" VcpAbiResult VCP_ABI_CALL TrafficAttach(VcpAbiQuery query) noexcept {
    if (state.active) return VCP_ABI_DUPLICATE;
    if (unsubscribe) return VCP_ABI_BUSY;
    if (!query) return VCP_ABI_ABSENT;

    VcpAbiTableV1_1 api{};
    auto result = query(VCP_ABI_MAJOR, VCP_ABI_MINOR_PROJECT_ID, &api.v1, sizeof(api));
    if (result != VCP_ABI_OK) return result;
    if (api.v1.major != VCP_ABI_MAJOR || api.v1.minor < VCP_ABI_MINOR_PROJECT_ID) {
        return VCP_ABI_VERSION;
    }
    if (api.v1.struct_size < sizeof(api) || api.v1.reserved || !api.discover_project ||
        !api.v1.subscribe || !api.v1.unsubscribe) return VCP_ABI_INVALID;

    VcpAbiProviderV1 provider{};
    result = api.discover_project(VCP_ABI_PROJECT_CORE_PLUS, required, 0,
                                  &provider, sizeof(provider));
    if (result != VCP_ABI_OK) return result;
    if (provider.struct_size < sizeof(provider) || provider.reserved ||
        !provider.generation || provider.generation == UINT64_MAX) return VCP_ABI_INVALID;
    if ((provider.negotiated & provider.capabilities & required) != required) {
        return VCP_ABI_UNSUPPORTED;
    }

    unsubscribe = api.v1.unsubscribe;
    for (std::size_t i = 0; i < sites.size(); ++i) {
        const VcpAbiSubscribeV1 request{sizeof(request), 0, provider.generation, sites[i],
                                        VCP_ABI_PROJECT_TRAFFIC_AI, observe, &state};
        result = api.v1.subscribe(&request, &tokens[i], sizeof(tokens[i]));
        if (result != VCP_ABI_OK) {
            // Keep a retained callback inert until the owner can retry detach.
            const auto rollback = detach();
            return rollback == VCP_ABI_OK ? result : rollback;
        }
    }
    state.active = 1;
    return VCP_ABI_OK;
}

extern "C" VcpAbiResult VCP_ABI_CALL TrafficDetach() noexcept {
    return detach();
}

extern "C" void VCP_ABI_CALL TrafficRead(TrafficPassiveSnapshot* out) noexcept {
    if (out) *out = state;
}

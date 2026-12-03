#include "client_fixture.h"

#include <array>

namespace {

VcpAbiTableV1 table{};
std::array<VcpAbiSubscriptionV1, 2> tokens{};
AbiTestTrace traceEvent{};
bool active{};

void VCP_ABI_CALL callback(void* userdata, const VcpAbiEventV1* event) noexcept {
    if (active && userdata == &tokens && event->struct_size >= sizeof(*event)) {
        traceEvent(10, event);
    }
}

VcpAbiResult detach() noexcept {
    active = false;
    VcpAbiResult failure = VCP_ABI_OK;
    for (auto& token : tokens) {
        if (!token.serial) continue;
        const auto result = table.unsubscribe(&token);
        if (result == VCP_ABI_OK) token = {};
        else if (failure == VCP_ABI_OK) failure = result;
    }
    if (failure == VCP_ABI_OK) traceEvent = nullptr;
    return failure;
}

} // namespace

extern "C" VcpAbiResult VCP_ABI_CALL AbiAttach(VcpAbiQuery query, AbiTestTrace trace) {
    if (tokens[0].serial || tokens[1].serial || !query || !trace) return VCP_ABI_INVALID;
    auto status = query(VCP_ABI_MAJOR, VCP_ABI_MINOR, &table, sizeof(table));
    if (status != VCP_ABI_OK) return status;
    VcpAbiProviderV1 provider{};
    status = table.discover(VCP_ABI_CAP_TICK | VCP_ABI_CAP_RESTART,
                            VCP_ABI_CAP_RADAR_MAP, &provider, sizeof(provider));
    if (status != VCP_ABI_OK) return status;
    constexpr std::array<uint32_t, 2> sites{VCP_ABI_TICK, VCP_ABI_RESTART};
    for (std::size_t i = 0; i < sites.size(); ++i) {
        const VcpAbiSubscribeV1 request{
            sizeof(request), 0, provider.generation, sites[i], 10, callback, &tokens};
        status = table.subscribe(&request, &tokens[i], sizeof(tokens[i]));
        if (status != VCP_ABI_OK) {
            const auto rollback = detach();
            return rollback == VCP_ABI_OK ? status : rollback;
        }
    }
    traceEvent = trace;
    active = true;
    return VCP_ABI_OK;
}

extern "C" VcpAbiResult VCP_ABI_CALL AbiDetach() {
    return detach();
}

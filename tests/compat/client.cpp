#include "abi.h"

#include <array>

namespace {

struct ClientSubscription {
    VcpCompatApi api{};
    VcpCompatToken token{};
    uint32_t owner{};
};

std::array<ClientSubscription, VCP_COMPAT_SITE_COUNT> subscriptions{};

void VCP_COMPAT_CALL receive(void* context, uint32_t site, uint64_t epoch,
                             uint64_t sequence) noexcept {
    const auto& subscription = *static_cast<const ClientSubscription*>(context);
    subscription.api.trace(subscription.api.host, subscription.owner, site, epoch, sequence);
}

} // namespace

extern "C" uint32_t VCP_COMPAT_CALL CompatAttach(const VcpCompatApi* api, uint32_t owner,
                                                uint32_t site) {
    if (site >= subscriptions.size() || !owner || !vcpCompatApiUsable(api)) {
        return VCP_COMPAT_REJECTED;
    }
    auto& entry = subscriptions[site];
    VcpCompatToken token{};
    if (entry.token.serial ||
        api->subscribe(api->host, site, owner, receive, &entry, &token) != VCP_COMPAT_OK) {
        return VCP_COMPAT_REJECTED;
    }
    entry = {*api, token, owner};
    return VCP_COMPAT_OK;
}

extern "C" uint32_t VCP_COMPAT_CALL CompatDetach(uint32_t site) {
    if (site >= subscriptions.size()) return VCP_COMPAT_REJECTED;
    auto& entry = subscriptions[site];
    if (!entry.token.serial ||
        entry.api.unsubscribe(entry.api.host, entry.token) != VCP_COMPAT_OK) {
        return VCP_COMPAT_REJECTED;
    }
    entry = {};
    return VCP_COMPAT_OK;
}

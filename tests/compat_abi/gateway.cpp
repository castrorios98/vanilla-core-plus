#include "gateway.hpp"

#include <algorithm>
#include <cstring>
#include <limits>

namespace vcp::compat::abi {
namespace {

constexpr auto all = static_cast<std::uint32_t>(VCP_ABI_CAP_ALL_V1);
constexpr auto counterEnd = std::numeric_limits<std::uint64_t>::max();

bool knownProject(std::uint32_t project) noexcept {
    return project >= VCP_ABI_PROJECT_CORE_PLUS && project <= VCP_ABI_PROJECT_GRAPHICS_PLUS;
}
static_assert(VCP_ABI_TICK == static_cast<int>(VCP_COMPAT_TICK));
static_assert(VCP_ABI_RADAR_MAP == static_cast<int>(VCP_COMPAT_RADAR_MAP));
static_assert(VCP_ABI_RADAR_MINIMAP == static_cast<int>(VCP_COMPAT_RADAR_MINIMAP));
static_assert(VCP_ABI_RESTART == static_cast<int>(VCP_COMPAT_RESTART));

VcpAbiResult translate(Result result) noexcept {
    switch (result) {
    case Result::Ok: return VCP_ABI_OK;
    case Result::Invalid: return VCP_ABI_INVALID;
    case Result::Busy: return VCP_ABI_BUSY;
    case Result::NotActive: return VCP_ABI_STALE;
    case Result::Conflict: return VCP_ABI_CONFLICT;
    case Result::WrongThread: return VCP_ABI_WRONG_THREAD;
    case Result::Rejected: return VCP_ABI_REJECTED;
    case Result::Capacity: return VCP_ABI_CAPACITY;
    }
    return VCP_ABI_REJECTED;
}

} // namespace

Gateway& gateway() noexcept {
    static Gateway instance;
    return instance;
}

VcpAbiResult Gateway::guard() const noexcept {
    if (hostThread_ != std::this_thread::get_id()) return VCP_ABI_WRONG_THREAD;
    return dispatching_ ? VCP_ABI_BUSY : VCP_ABI_OK;
}

Gateway::Provider* Gateway::lookup(std::uint64_t generation) noexcept {
    if (!generation) return nullptr;
    const auto found = std::find_if(providers_.begin(), providers_.end(),
                                   [=](const Provider& row) { return row.generation == generation; });
    return found == providers_.end() ? nullptr : &*found;
}

bool Gateway::current(Provider& provider) noexcept {
    if (!provider.conflict && provider.implementation->identity().generation != provider.generation) {
        provider.conflict = true;
    }
    return !provider.conflict;
}

VcpAbiResult Gateway::mount(Coordinator& provider, std::uint32_t project) noexcept {
    if (auto status = guard(); status != VCP_ABI_OK) return status;
    if (!knownProject(project)) return VCP_ABI_INVALID;
    const auto identity = provider.identity();
    if (!identity.generation) return VCP_ABI_CONFLICT;
    if (identity.generation == counterEnd) return VCP_ABI_CAPACITY;
    if (identity.generation <= lastGeneration_) return VCP_ABI_STALE;
    // CORE-041: a second provider for a project already mounted would make
    // project-scoped discovery ambiguous and could look like an overwrite.
    // Refuse it and leave the existing provider untouched.
    const auto duplicate = std::find_if(providers_.begin(), providers_.end(),
                                        [&](const Provider& row) {
                                            return row.implementation && row.project == project;
                                        });
    if (duplicate != providers_.end()) return VCP_ABI_DUPLICATE;
    const auto slot = std::find_if(providers_.begin(), providers_.end(),
                                   [](const Provider& row) { return !row.implementation; });
    if (slot == providers_.end()) return VCP_ABI_CAPACITY;
    *slot = {&provider, identity.generation, project, identity.sites, false};
    if (identity.generation > lastGeneration_) lastGeneration_ = identity.generation;
    ++providerCount_;
    return VCP_ABI_OK;
}

VcpAbiResult Gateway::retire(std::uint64_t generation) noexcept {
    if (auto status = guard(); status != VCP_ABI_OK) return status;
    auto* provider = lookup(generation);
    if (!provider) return VCP_ABI_STALE;
    const auto result = provider->implementation->close();
    if (result != Result::Ok) return translate(result);
    // CORE-041: rows for this generation are stale once the provider is gone.
    // Keeping them would leak fixed capacity and could route a late callback.
    for (auto& item : subscriptions_) {
        if (item.internal.provider != generation) continue;
        item = {};
        ++dropped_subscriptions_;
    }
    *provider = {};
    --providerCount_;
    return VCP_ABI_OK;
}

VcpAbiResult Gateway::discover(std::uint32_t required, std::uint32_t optional,
                               VcpAbiProviderV1* out, std::uint32_t size) noexcept {
    return discoverFor(0, required, optional, out, size);
}

VcpAbiResult Gateway::discoverProject(std::uint32_t project, std::uint32_t required,
                                      std::uint32_t optional, VcpAbiProviderV1* out,
                                      std::uint32_t size) noexcept {
    if (!knownProject(project)) {
        const auto status = guard();
        return status == VCP_ABI_OK ? VCP_ABI_INVALID : status;
    }
    return discoverFor(project, required, optional, out, size);
}

VcpAbiResult Gateway::discoverFor(std::uint32_t project, std::uint32_t required,
                                  std::uint32_t optional, VcpAbiProviderV1* out,
                                  std::uint32_t size) noexcept {
    if (auto status = guard(); status != VCP_ABI_OK) return status;
    if (!out) return VCP_ABI_INVALID;
    if (size < sizeof(*out)) return VCP_ABI_BUFFER_TOO_SMALL;
    if (!providerCount_) return VCP_ABI_ABSENT;
    if (!project) {
        if (providerCount_ != 1) return VCP_ABI_AMBIGUOUS;
        auto slot = std::find_if(providers_.begin(), providers_.end(),
                                 [](const Provider& row) { return row.implementation != nullptr; });
        if (!current(*slot)) return VCP_ABI_CONFLICT;
        if ((required & slot->capabilities) != required) return VCP_ABI_UNSUPPORTED;
        *out = {sizeof(*out), 0, slot->generation, slot->capabilities,
                (required | optional) & slot->capabilities};
        return VCP_ABI_OK;
    }
    Provider* match = nullptr;
    std::size_t matches = 0;
    for (auto& row : providers_) {
        if (!row.implementation || row.project != project) continue;
        match = &row;
        ++matches;
    }
    if (!matches) return VCP_ABI_UNSUPPORTED;
    if (matches > 1) return VCP_ABI_AMBIGUOUS;
    if (!current(*match)) return VCP_ABI_CONFLICT;
    if ((required & match->capabilities) != required) return VCP_ABI_UNSUPPORTED;
    *out = {sizeof(*out), 0, match->generation, match->capabilities,
            (required | optional) & match->capabilities};
    return VCP_ABI_OK;
}

VcpAbiResult Gateway::subscribe(const VcpAbiSubscribeV1* request, VcpAbiSubscriptionV1* out,
                                std::uint32_t size) noexcept {
    if (auto status = guard(); status != VCP_ABI_OK) return status;
    if (!request || !out) return VCP_ABI_INVALID;
    if (request->struct_size < sizeof(*request) || size < sizeof(*out)) {
        return VCP_ABI_BUFFER_TOO_SMALL;
    }
    if (request->reserved || request->site >= VCP_ABI_SITE_COUNT || !request->consumer ||
        !request->callback || !request->generation) return VCP_ABI_INVALID;
    auto* provider = lookup(request->generation);
    if (!provider) return VCP_ABI_STALE;
    if (!current(*provider)) return VCP_ABI_CONFLICT;
    const auto bit = 1u << request->site;
    if (!(all & bit) || !(provider->capabilities & bit)) return VCP_ABI_UNSUPPORTED;

    Subscription* empty = nullptr;
    std::size_t siteCount = 0;
    for (auto& item : subscriptions_) {
        if (!item.internal.serial && !empty) empty = &item;
        if (item.internal.provider != request->generation || item.site != request->site) continue;
        if (item.owner == request->consumer) return VCP_ABI_DUPLICATE;
        ++siteCount;
    }
    if (!empty || siteCount >= TickBroker::capacity) return VCP_ABI_CAPACITY;
    VcpCompatToken token{};
    const auto result = provider->implementation->subscribe(request->site, request->consumer,
                                                            deliver, empty, token);
    if (result != Result::Ok) return translate(result);
    *empty = {request->callback, request->userdata, token, request->consumer, request->site};
    *out = {token.provider, token.serial};
    return VCP_ABI_OK;
}

VcpAbiResult Gateway::unsubscribe(const VcpAbiSubscriptionV1* token) noexcept {
    if (auto status = guard(); status != VCP_ABI_OK) return status;
    if (!token || !token->serial || !token->generation) return VCP_ABI_INVALID;
    auto* provider = lookup(token->generation);
    if (!provider) return VCP_ABI_STALE;
    const auto slot = std::find_if(subscriptions_.begin(), subscriptions_.end(),
                                   [=](const Subscription& item) {
        return item.internal.provider == token->generation && item.internal.serial == token->serial;
    });
    if (slot == subscriptions_.end()) return VCP_ABI_STALE;
    const auto result = provider->implementation->unsubscribe(slot->internal);
    if (result != Result::Ok) return translate(result);
    *slot = {};
    return VCP_ABI_OK;
}

void VCP_COMPAT_CALL Gateway::deliver(void* context, std::uint32_t site,
                                     std::uint64_t epoch, std::uint64_t sequence) noexcept {
    const auto& subscription = *static_cast<const Subscription*>(context);
    const VcpAbiEventV1 event{sizeof(VcpAbiEventV1), site, epoch, sequence};
    subscription.callback(subscription.userdata, &event);
}

VcpAbiResult Gateway::publish(std::uint64_t generation, std::uint32_t site, Tick tick) noexcept {
    if (auto status = guard(); status != VCP_ABI_OK) return status;
    auto* provider = lookup(generation);
    if (!provider) return VCP_ABI_STALE;
    if (provider->conflict) return VCP_ABI_CONFLICT;
    if (site >= VCP_ABI_SITE_COUNT || !(provider->capabilities & (1u << site))) {
        return VCP_ABI_UNSUPPORTED;
    }
    dispatching_ = true;
    const auto result = provider->implementation->publish(site, tick);
    dispatching_ = false;
    if (result == Result::Conflict) provider->conflict = true;
    return translate(result);
}

} // namespace vcp::compat::abi

extern "C" {

static VcpAbiResult VCP_ABI_CALL discover(uint32_t required, uint32_t optional,
                                         VcpAbiProviderV1* out, uint32_t size) noexcept {
    return vcp::compat::abi::gateway().discover(required, optional, out, size);
}

static VcpAbiResult VCP_ABI_CALL discoverProject(uint32_t project, uint32_t required,
                                                uint32_t optional, VcpAbiProviderV1* out,
                                                uint32_t size) noexcept {
    return vcp::compat::abi::gateway().discoverProject(project, required, optional, out, size);
}

static VcpAbiResult VCP_ABI_CALL subscribe(const VcpAbiSubscribeV1* request,
                                          VcpAbiSubscriptionV1* out, uint32_t size) noexcept {
    return vcp::compat::abi::gateway().subscribe(request, out, size);
}

static VcpAbiResult VCP_ABI_CALL unsubscribe(const VcpAbiSubscriptionV1* token) noexcept {
    return vcp::compat::abi::gateway().unsubscribe(token);
}

VcpAbiResult VCP_ABI_CALL VanillaPlus_QueryAbi(uint32_t major, uint32_t minMinor,
                                             VcpAbiTableV1* out, uint32_t size) noexcept {
    if (!out) return VCP_ABI_INVALID;
    if (size < sizeof(*out)) return VCP_ABI_BUFFER_TOO_SMALL;
    if (major != VCP_ABI_MAJOR || minMinor > VCP_ABI_MINOR_PROJECT_ID) return VCP_ABI_VERSION;
    const VcpAbiTableV1 legacy{
        sizeof(*out), VCP_ABI_MAJOR, VCP_ABI_MINOR, 0, discover, subscribe, unsubscribe};
    if (minMinor == VCP_ABI_MINOR) {
        *out = legacy;
        return VCP_ABI_OK;
    }
    if (size < sizeof(VcpAbiTableV1_1)) return VCP_ABI_BUFFER_TOO_SMALL;
    VcpAbiTableV1_1 extended{legacy, discoverProject};
    extended.v1.struct_size = sizeof(extended);
    extended.v1.minor = VCP_ABI_MINOR_PROJECT_ID;
    std::memcpy(static_cast<void*>(out), &extended, sizeof(extended));
    return VCP_ABI_OK;
}

} // extern "C"

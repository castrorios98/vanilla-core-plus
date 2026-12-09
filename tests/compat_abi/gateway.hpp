#pragma once

#include <algorithm>

#include "vcp/compat_abi.h"
#include "../compat/coordinator.hpp"

namespace vcp::compat::abi {

// Host-resident reference adapter. Its lifetime is the whole test process.
// Only the host holds Coordinator references, with retire before destruction.
class Gateway final {
public:
    Gateway() = default;
    Gateway(const Gateway&) = delete;
    Gateway& operator=(const Gateway&) = delete;

    VcpAbiResult mount(Coordinator& provider, std::uint32_t project = VCP_ABI_PROJECT_CORE_PLUS) noexcept;
    VcpAbiResult retire(std::uint64_t generation) noexcept;
    // CORE-041: subscription rows dropped by a successful retire. They are
    // stale by definition, so they must not hold capacity after the provider
    // leaves. Bounded: never exceeds the fixed subscription array.
    std::uint64_t droppedSubscriptions() const noexcept { return dropped_subscriptions_; }
    // Non-empty subscription rows. Bounded by the fixed array size.
    std::size_t activeSubscriptions() const noexcept {
        return static_cast<std::size_t>(std::count_if(
            subscriptions_.begin(), subscriptions_.end(),
            [](const Subscription& item) { return item.internal.serial != 0; }));
    }
    VcpAbiResult publish(std::uint64_t generation, std::uint32_t site, Tick tick) noexcept;

    VcpAbiResult discover(std::uint32_t required, std::uint32_t optional,
                          VcpAbiProviderV1* out, std::uint32_t size) noexcept;
    VcpAbiResult discoverProject(std::uint32_t project, std::uint32_t required,
                                std::uint32_t optional, VcpAbiProviderV1* out,
                                std::uint32_t size) noexcept;
    VcpAbiResult subscribe(const VcpAbiSubscribeV1* request, VcpAbiSubscriptionV1* out,
                           std::uint32_t size) noexcept;
    VcpAbiResult unsubscribe(const VcpAbiSubscriptionV1* token) noexcept;

private:
    struct Provider {
        Coordinator* implementation{};
        std::uint64_t generation{};
        std::uint32_t project{};
        std::uint32_t capabilities{};
        bool conflict{};
    };
    struct Subscription {
        VcpAbiCallbackV1 callback{};
        void* userdata{};
        VcpCompatToken internal{};
        std::uint32_t owner{};
        std::uint32_t site{};
    };

    VcpAbiResult guard() const noexcept;
    VcpAbiResult discoverFor(std::uint32_t project, std::uint32_t required,
                             std::uint32_t optional, VcpAbiProviderV1* out,
                             std::uint32_t size) noexcept;
    Provider* lookup(std::uint64_t generation) noexcept;
    bool current(Provider& provider) noexcept;
    static void VCP_COMPAT_CALL deliver(void* context, std::uint32_t site,
                                        std::uint64_t epoch, std::uint64_t sequence) noexcept;

    const std::thread::id hostThread_ = std::this_thread::get_id();
    std::array<Provider, 4> providers_{};
    std::array<Subscription, VCP_ABI_SITE_COUNT * TickBroker::capacity> subscriptions_{};
    std::uint64_t lastGeneration_{};
    std::uint64_t dropped_subscriptions_{};
    std::size_t providerCount_{};
    bool dispatching_{};
};

// The reference host initializes this on its owner thread before exposing Query.
Gateway& gateway() noexcept;

} // namespace vcp::compat::abi

extern "C" VcpAbiResult VCP_ABI_CALL VanillaPlus_QueryAbi(
    uint32_t major, uint32_t min_minor, VcpAbiTableV1* out, uint32_t out_size) noexcept;

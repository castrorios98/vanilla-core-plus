#pragma once

#include "abi.h"
#include "vcp/tick_broker.hpp"

#include <array>
#include <cstdint>
#include <thread>

namespace vcp::compat {

enum class Result { Ok, Invalid, Busy, NotActive, Conflict, WrongThread, Rejected, Capacity };
enum class Discovery { Absent, Available, Incompatible, Ambiguous };

// One synthetic byte array per site. No address space or write API is exposed.
using Sites = std::array<std::array<std::uint8_t, 5>, VCP_COMPAT_SITE_COUNT>;
class SiteLedger {
public:
    SiteLedger(const Sites& observed, Sites expected) noexcept
        : observed_(observed), expected_(expected) {}
    SiteLedger(const SiteLedger&) = delete;
    SiteLedger& operator=(const SiteLedger&) = delete;
    bool onHostThread() const noexcept { return thread_ == std::this_thread::get_id(); }
    bool claim(std::uint64_t generation) noexcept;
    bool matches(std::uint64_t generation) const noexcept;
    void release(std::uint64_t generation) noexcept;
private:
    const std::thread::id thread_ = std::this_thread::get_id();
    const Sites& observed_;
    const Sites expected_;
    std::uint64_t owner_{};
    std::uint64_t lastGeneration_{};
};

Discovery discover(const VcpCompatApi* first,
                   const VcpCompatApi* second = nullptr,
                   std::uint32_t required = VCP_COMPAT_ALL_SITES) noexcept;

class Coordinator {
public:
    struct Identity {
        std::uint64_t generation{};
        std::uint32_t sites{};
    };
    Coordinator(SiteLedger& ledger, std::uint64_t generation,
                std::uint64_t initialEpoch,
                std::uint32_t sites = VCP_COMPAT_ALL_SITES,
                std::uint64_t firstSerial = 1) noexcept;
    Coordinator(const Coordinator&) = delete;
    Coordinator& operator=(const Coordinator&) = delete;

    Result start() noexcept;
    Result subscribe(std::uint32_t site, std::uint32_t owner, VcpCompatCallback callback,
                     void* client, VcpCompatToken& token) noexcept;
    Result unsubscribe(VcpCompatToken token) noexcept;
    Result publish(std::uint32_t site, Tick tick) noexcept;
    Result close() noexcept;
    Identity identity() const noexcept;
    VcpCompatApi api(void* host, VcpCompatSubscribe subscribeEntry,
                     VcpCompatUnsubscribe unsubscribeEntry, VcpCompatTrace trace) const noexcept;

private:
    struct Slot {
        VcpCompatCallback callback{};
        void* client{};
        std::uint32_t site{};
        Subscription brokerToken{};
        std::uint64_t serial{};
    };
    Result ready() noexcept;
    static void notify(void* context, Tick tick) noexcept;

    SiteLedger& ledger_;
    const std::uint64_t generation_;
    const std::uint32_t sites_;
    std::uint64_t epoch_;
    std::uint64_t nextSerial_;
    std::array<TickBroker, VCP_COMPAT_SITE_COUNT> brokers_;
    std::array<Slot, VCP_COMPAT_SITE_COUNT * TickBroker::capacity> slots_{};
    bool started_ = false;
    bool active_ = false;
    bool dispatching_ = false;
    bool conflict_ = false;
};

} // namespace vcp::compat

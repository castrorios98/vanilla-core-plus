#pragma once

#include "vcp/compat_abi.h"
#include "vcp/coop_abi.h"
#include "vcp/tick_broker.hpp"
#include "vcp/executable_identity.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace vcp {

struct PoliceIdentitySnapshot {
    bool valid = false;
    std::uint64_t generation = 0;
    std::uint64_t epoch = 0;
    std::uint64_t sequence = 0;
    std::uint32_t site = 0;
    ExecutableFingerprint fingerprint{};
};

class PoliceIdentityProvider {
public:
    explicit PoliceIdentityProvider(TickBroker& tick_broker) noexcept;

    PoliceIdentityProvider(const PoliceIdentityProvider&) = delete;
    PoliceIdentityProvider& operator=(const PoliceIdentityProvider&) = delete;

    void onCompatEvent(const VcpAbiEventV1* event) noexcept;
    void onCoopEvent(const void* event_data, std::size_t event_size) noexcept;
    void onTick(const Tick& tick) noexcept;

    PoliceIdentitySnapshot snapshot() const noexcept;

    static constexpr std::uint32_t kProjectId = VCP_ABI_PROJECT_POLICE_AI;

private:
    void updateFromCompatEvent(const VcpAbiEventV1* event) noexcept;
    void updateFromCoopEvent(const VcpCoopEvent* event) noexcept;
    void handleRestart(const VcpCoopEvent* event) noexcept;
    void updateFromTick(const Tick& tick) noexcept;
    bool verifyCompatProvenance(std::uint64_t epoch, std::uint64_t sequence, std::uint32_t site) const noexcept;
    bool verifyCoopProvenance(std::uint64_t generation, std::uint64_t epoch, std::uint64_t sequence) const noexcept;
    void clearIdentity() noexcept;

    TickBroker& tick_broker_;
    Subscription tick_subscription_;
    bool tick_subscribed_ = false;

    std::uint64_t known_generation_ = 0;
    std::uint64_t known_epoch_ = 0;
    std::uint64_t known_sequence_ = 0;
    std::uint32_t known_site_ = 0;
    ExecutableFingerprint known_fingerprint_{};
    bool identity_valid_ = false;

    Tick last_tick_{0, 0};
};

} // namespace vcp
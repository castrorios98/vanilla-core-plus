#include "vcp/police_identity.hpp"
#include "vcp/coop_abi.h"

#include <cstring>

namespace vcp {

PoliceIdentityProvider::PoliceIdentityProvider(TickBroker& tick_broker) noexcept
    : tick_broker_(tick_broker) {
    auto result = tick_broker_.subscribe(kProjectId, [](void* ctx, Tick tick) noexcept {
        auto* self = static_cast<PoliceIdentityProvider*>(ctx);
        self->onTick(tick);
    }, this, tick_subscription_);
    tick_subscribed_ = (result == TickResult::Ok);
}

void PoliceIdentityProvider::onCompatEvent(const VcpAbiEventV1* event) noexcept {
    if (!event || event->struct_size != sizeof(VcpAbiEventV1)) {
        return;
    }
    if (event->site != VCP_ABI_TICK) {
        return;
    }
    updateFromCompatEvent(event);
}

void PoliceIdentityProvider::onCoopEvent(const void* event_data, std::size_t event_size) noexcept {
    if (!event_data || event_size < sizeof(VcpCoopEvent)) {
        return;
    }

    const auto* coop_event = static_cast<const VcpCoopEvent*>(event_data);
    if (coop_event->struct_size != sizeof(VcpCoopEvent)) {
        return;
    }

    if (coop_event->kind == VCP_COOP_RESTART) {
        handleRestart(coop_event);
    } else if (coop_event->kind == VCP_COOP_TICK) {
        updateFromCoopEvent(coop_event);
    }
}

void PoliceIdentityProvider::onTick(const Tick& tick) noexcept {
    updateFromTick(tick);
}

PoliceIdentitySnapshot PoliceIdentityProvider::snapshot() const noexcept {
    PoliceIdentitySnapshot snap{};
    snap.valid = identity_valid_;
    if (identity_valid_) {
        snap.generation = known_generation_;
        snap.epoch = known_epoch_;
        snap.sequence = known_sequence_;
        snap.site = known_site_;
        snap.fingerprint = known_fingerprint_;
    }
    return snap;
}

void PoliceIdentityProvider::updateFromCompatEvent(const VcpAbiEventV1* event) noexcept {
    if (!verifyCompatProvenance(event->epoch, event->sequence, event->site)) {
        return;
    }

    known_epoch_ = event->epoch;
    known_sequence_ = event->sequence;
    known_site_ = event->site;
    identity_valid_ = true;
}

void PoliceIdentityProvider::updateFromCoopEvent(const VcpCoopEvent* event) noexcept {
    if (!verifyCoopProvenance(event->generation, event->epoch, event->sequence)) {
        return;
    }

    known_generation_ = event->generation;
    known_epoch_ = event->epoch;
    known_sequence_ = event->sequence;
    known_site_ = VCP_ABI_TICK;
    identity_valid_ = true;
}

void PoliceIdentityProvider::handleRestart(const VcpCoopEvent* event) noexcept {
    if (event->generation == 0) {
        return;
    }
    known_generation_ = event->generation;
    known_epoch_ = event->epoch;
    known_sequence_ = event->sequence;
    known_site_ = VCP_ABI_TICK;
    identity_valid_ = true;
}

void PoliceIdentityProvider::updateFromTick(const Tick& tick) noexcept {
    if (tick.epoch == 0 && tick.sequence == 0) {
        return;
    }

    if (!verifyCompatProvenance(tick.epoch, tick.sequence, VCP_ABI_TICK)) {
        return;
    }

    known_epoch_ = tick.epoch;
    known_sequence_ = tick.sequence;
    known_site_ = VCP_ABI_TICK;
    identity_valid_ = true;
    last_tick_ = tick;
}

bool PoliceIdentityProvider::verifyCompatProvenance(std::uint64_t epoch,
                                                    std::uint64_t sequence,
                                                    std::uint32_t site) const noexcept {
    if (site != VCP_ABI_TICK) {
        return false;
    }
    if (epoch == 0 && sequence == 0) {
        return false;
    }

    if (known_epoch_ != 0 || known_sequence_ != 0) {
        if (epoch < known_epoch_ ||
            (epoch == known_epoch_ && sequence <= known_sequence_)) {
            return false;
        }
    }
    return true;
}

bool PoliceIdentityProvider::verifyCoopProvenance(std::uint64_t generation,
                                                  std::uint64_t epoch,
                                                  std::uint64_t sequence) const noexcept {
    if (generation == 0) {
        return false;
    }
    if (epoch == 0 && sequence == 0) {
        return false;
    }

    if (known_generation_ != 0) {
        if (generation != known_generation_) {
            if (epoch == 1 && sequence == 1) {
                return true;
            }
            return false;
        }
    }

    if (known_epoch_ != 0 || known_sequence_ != 0) {
        if (epoch < known_epoch_ ||
            (epoch == known_epoch_ && sequence <= known_sequence_)) {
            return false;
        }
    }
    return true;
}

void PoliceIdentityProvider::clearIdentity() noexcept {
    known_generation_ = 0;
    known_epoch_ = 0;
    known_sequence_ = 0;
    known_site_ = 0;
    known_fingerprint_ = {};
    identity_valid_ = false;
}

} // namespace vcp
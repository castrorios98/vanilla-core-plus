#include "coordinator.hpp"

#include <algorithm>
#include <limits>

namespace vcp::compat {

bool SiteLedger::claim(std::uint64_t generation) noexcept {
    if (!onHostThread() || owner_ || generation <= lastGeneration_ ||
        observed_ != expected_) {
        return false;
    }
    owner_ = lastGeneration_ = generation;
    return true;
}

bool SiteLedger::matches(std::uint64_t generation) const noexcept {
    return onHostThread() && generation && owner_ == generation && observed_ == expected_;
}

void SiteLedger::release(std::uint64_t generation) noexcept {
    if (onHostThread() && owner_ == generation) owner_ = 0;
}

Discovery discover(const VcpCompatApi* first, const VcpCompatApi* second) noexcept {
    if (first && second) return Discovery::Ambiguous;
    const auto* candidate = first ? first : second;
    if (!candidate) return Discovery::Absent;
    if (candidate->version != VCP_COMPAT_VERSION ||
        candidate->size < sizeof(VcpCompatApi) ||
        (candidate->sites & VCP_COMPAT_ALL_SITES) != VCP_COMPAT_ALL_SITES ||
        !candidate->generation || !candidate->host || !candidate->subscribe ||
        !candidate->unsubscribe || !candidate->trace) {
        return Discovery::Incompatible;
    }
    return Discovery::Available;
}

Coordinator::Coordinator(SiteLedger& ledger, std::uint64_t generation,
                         std::uint64_t initialEpoch) noexcept
    : ledger_(ledger), generation_(generation), epoch_(initialEpoch),
      brokers_{TickBroker{generation, TickOrder::Owner},
               TickBroker{generation, TickOrder::Owner},
               TickBroker{generation, TickOrder::Owner},
               TickBroker{generation, TickOrder::Owner}} {}

Result Coordinator::start() noexcept {
    if (!ledger_.onHostThread()) return Result::WrongThread;
    if (started_ || !generation_ || !epoch_) return Result::Invalid;
    if (!ledger_.claim(generation_)) return Result::Conflict;
    started_ = active_ = true;
    return Result::Ok;
}

Result Coordinator::ready() noexcept {
    if (!ledger_.onHostThread()) return Result::WrongThread;
    if (!active_) return Result::NotActive;
    if (dispatching_) return Result::Busy;
    if (!ledger_.matches(generation_)) conflict_ = true;
    return conflict_ ? Result::Conflict : Result::Ok;
}

Result Coordinator::subscribe(std::uint32_t site, std::uint32_t owner,
                              VcpCompatCallback callback, void* client,
                              VcpCompatToken& token) noexcept {
    if (auto status = ready(); status != Result::Ok) return status;
    if (site >= brokers_.size() || !owner || !callback) return Result::Invalid;
    auto slot = std::find_if(slots_.begin(), slots_.end(),
                            [](const Slot& entry) { return !entry.serial; });
    if (slot == slots_.end() || nextSerial_ == std::numeric_limits<std::uint64_t>::max()) {
        return Result::Rejected;
    }
    Subscription brokerToken{};
    if (brokers_[site].subscribe(owner, notify, &*slot, brokerToken) != TickResult::Ok) {
        return Result::Rejected;
    }
    *slot = {callback, client, site, brokerToken, nextSerial_++};
    token = {generation_, slot->serial};
    return Result::Ok;
}

Result Coordinator::unsubscribe(VcpCompatToken token) noexcept {
    if (!ledger_.onHostThread()) return Result::WrongThread;
    if (!active_) return Result::NotActive;
    if (dispatching_) return Result::Busy;
    if (token.provider != generation_ || !token.serial) return Result::Invalid;
    auto slot = std::find_if(slots_.begin(), slots_.end(),
                            [&](const Slot& entry) { return entry.serial == token.serial; });
    if (slot == slots_.end() ||
        brokers_[slot->site].unsubscribe(slot->brokerToken) != TickResult::Ok) {
        return Result::Rejected;
    }
    *slot = {};
    return Result::Ok;
}

void Coordinator::notify(void* context, Tick tick) noexcept {
    const auto& slot = *static_cast<const Slot*>(context);
    slot.callback(slot.client, slot.site, tick.epoch, tick.sequence);
}

Result Coordinator::publish(std::uint32_t site, Tick tick) noexcept {
    if (auto status = ready(); status != Result::Ok) return status;
    if (site >= brokers_.size() ||
        (site == VCP_COMPAT_RESTART ? tick.epoch <= epoch_ : tick.epoch != epoch_)) {
        return Result::Invalid;
    }
    dispatching_ = true;
    const auto result = brokers_[site].dispatch(tick);
    dispatching_ = false;
    if (result != TickResult::Ok) return Result::Rejected;
    if (site == VCP_COMPAT_RESTART) epoch_ = tick.epoch;
    return Result::Ok;
}

Result Coordinator::close() noexcept {
    if (!ledger_.onHostThread()) return Result::WrongThread;
    if (!active_) return Result::NotActive;
    if (dispatching_ || std::any_of(slots_.begin(), slots_.end(),
                                   [](const Slot& entry) { return entry.serial != 0; })) {
        return Result::Busy;
    }
    // Release bookkeeping even after foreign bytes, without touching the bytes.
    ledger_.release(generation_);
    active_ = false;
    return Result::Ok;
}

VcpCompatApi Coordinator::api(void* host, VcpCompatSubscribe subscribeEntry,
                              VcpCompatUnsubscribe unsubscribeEntry,
                              VcpCompatTrace trace) const noexcept {
    if (!ledger_.matches(generation_) || !active_ || conflict_) return {};
    return {VCP_COMPAT_VERSION, static_cast<std::uint32_t>(sizeof(VcpCompatApi)),
            VCP_COMPAT_ALL_SITES, generation_, host, subscribeEntry, unsubscribeEntry, trace};
}

} // namespace vcp::compat

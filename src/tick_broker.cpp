#include "vcp/tick_broker.hpp"
#include <limits>
namespace vcp {
TickResult TickBroker::subscribe(std::uint32_t owner,TickCallback fn,void* context,Subscription& out) noexcept {
    if(dispatching_)return TickResult::Busy;
    if(closed_)return TickResult::Closed;
    if(!provider_ || !owner || !fn)return TickResult::Invalid;
    for(std::size_t i=0;i<count_;++i)if(entries_[i].owner==owner)return TickResult::Duplicate;
    if(count_==capacity)return TickResult::Full;
    if(next_==std::numeric_limits<std::uint64_t>::max())return TickResult::Exhausted;
    const Subscription token{provider_,next_++};
    auto position = count_;
    if (order_ == TickOrder::Owner) {
        while (position > 0 && entries_[position - 1].owner > owner) {
            entries_[position] = entries_[position - 1];
            --position;
        }
    }
    entries_[position] = {owner, fn, context, token};
    ++count_;
    out=token;
    return TickResult::Ok;
}
TickResult TickBroker::unsubscribe(Subscription token) noexcept {
    if(dispatching_)return TickResult::Busy;
    if(closed_)return TickResult::Closed;
    if(!provider_ || !token.provider || !token.serial)return TickResult::Invalid;
    if(token.provider!=provider_)return TickResult::Stale;
    for(std::size_t i=0;i<count_;++i)if(sameSubscription(entries_[i].token,token)){
        for(std::size_t j=i+1;j<count_;++j)entries_[j-1]=entries_[j];
        entries_[--count_]={};
        return TickResult::Ok;
    }
    return TickResult::Missing;
}
TickResult TickBroker::dispatch(Tick tick) noexcept {
    if(dispatching_)return TickResult::Busy;
    if(closed_)return TickResult::Closed;
    if(!provider_ || !tick.epoch || !tick.sequence)return TickResult::Invalid;
    if(tick.epoch<last_.epoch || (tick.epoch==last_.epoch && tick.sequence<=last_.sequence))
        return TickResult::Stale;
    last_=tick;
    dispatching_=true;
    for(std::size_t i=0;i<count_;++i)entries_[i].fn(entries_[i].context,tick);
    dispatching_=false;
    return TickResult::Ok;
}
TickResult TickBroker::close() noexcept {
    if(dispatching_ || count_)return TickResult::Busy;
    closed_=true;
    return TickResult::Ok;
}
}

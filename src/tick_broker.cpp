#include "vcp/tick_broker.hpp"
namespace vcp {
TickResult TickBroker::subscribe(std::uint32_t owner,TickCallback fn,void* context) noexcept {
    if(dispatching_)return TickResult::Busy;
    if(!owner || !fn)return TickResult::Invalid;
    for(std::size_t i=0;i<count_;++i)if(entries_[i].owner==owner)return TickResult::Duplicate;
    if(count_==capacity)return TickResult::Full;
    entries_[count_++]={owner,fn,context};
    return TickResult::Ok;
}
TickResult TickBroker::unsubscribe(std::uint32_t owner) noexcept {
    if(dispatching_)return TickResult::Busy;
    if(!owner)return TickResult::Invalid;
    for(std::size_t i=0;i<count_;++i)if(entries_[i].owner==owner){
        for(std::size_t j=i+1;j<count_;++j)entries_[j-1]=entries_[j];
        entries_[--count_]={};
        return TickResult::Ok;
    }
    return TickResult::Missing;
}
TickResult TickBroker::dispatch(Tick tick) noexcept {
    if(dispatching_)return TickResult::Busy;
    if(!tick.epoch || !tick.sequence)return TickResult::Invalid;
    if(tick.epoch<last_.epoch || (tick.epoch==last_.epoch && tick.sequence<=last_.sequence))
        return TickResult::Stale;
    last_=tick;
    dispatching_=true;
    for(std::size_t i=0;i<count_;++i)entries_[i].fn(entries_[i].context,tick);
    dispatching_=false;
    return TickResult::Ok;
}
}

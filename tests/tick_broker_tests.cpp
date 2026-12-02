#include "vcp/tick_broker.hpp"
#include <cstdlib>
#include <iostream>
using namespace vcp;
#define CHECK(x) do { if(!(x)){std::cerr<<"FAILED line "<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;} }while(0)
struct State { TickBroker* broker; Subscription token{}; unsigned calls=0; TickResult recursive=TickResult::Ok, removal=TickResult::Ok, closing=TickResult::Ok; };
void callback(void* p,Tick t) noexcept {
    auto& s=*static_cast<State*>(p);++s.calls;
    s.recursive=s.broker->dispatch(t);
    s.removal=s.broker->unsubscribe(s.token);
    s.closing=s.broker->close();
}
int main(){
    TickBroker b(100),other(101),invalid(0);State a{&b},c{&b};
    Subscription dummy{};
    CHECK(invalid.subscribe(1,callback,&a,dummy)==TickResult::Invalid);
    CHECK(invalid.dispatch({1,1})==TickResult::Invalid);
    CHECK(b.subscribe(0,callback,&a,dummy)==TickResult::Invalid);
    CHECK(b.subscribe(1,nullptr,&a,dummy)==TickResult::Invalid);
    CHECK(b.subscribe(1,callback,&a,a.token)==TickResult::Ok);
    CHECK(b.subscribe(1,callback,&c,dummy)==TickResult::Duplicate && !dummy.serial);
    CHECK(b.subscribe(2,callback,&c,c.token)==TickResult::Ok);
    CHECK(other.unsubscribe(a.token)==TickResult::Stale);
    CHECK(b.close()==TickResult::Busy);
    CHECK(b.dispatch({0,1})==TickResult::Invalid);
    CHECK(b.dispatch({1,1})==TickResult::Ok && a.calls==1 && c.calls==1);
    CHECK(a.recursive==TickResult::Busy && a.removal==TickResult::Busy && a.closing==TickResult::Busy);
    CHECK(b.dispatch({1,1})==TickResult::Stale && a.calls==1);
    const auto old=a.token;
    CHECK(b.unsubscribe(old)==TickResult::Ok && b.unsubscribe(old)==TickResult::Missing);
    CHECK(b.dispatch({1,2})==TickResult::Ok && a.calls==1 && c.calls==2);
    CHECK(b.subscribe(1,callback,&a,a.token)==TickResult::Ok && !sameSubscription(old,a.token));
    CHECK(b.unsubscribe(old)==TickResult::Missing);
    CHECK(b.dispatch({2,1})==TickResult::Ok && a.calls==2 && c.calls==3);
    CHECK(b.dispatch({1,99})==TickResult::Stale);
    CHECK(b.unsubscribe(a.token)==TickResult::Ok);
    std::array<Subscription,15> more{};
    for(std::uint32_t i=3;i<=17;++i)CHECK(b.subscribe(i,callback,&c,more[i-3])==TickResult::Ok);
    CHECK(b.subscribe(18,callback,&c,dummy)==TickResult::Full);
    for(auto token:more)CHECK(b.unsubscribe(token)==TickResult::Ok);
    CHECK(b.unsubscribe(c.token)==TickResult::Ok);
    CHECK(b.close()==TickResult::Ok && b.close()==TickResult::Ok);
    CHECK(b.subscribe(1,callback,&a,dummy)==TickResult::Closed);
    CHECK(b.dispatch({3,1})==TickResult::Closed);
    CHECK(b.unsubscribe(old)==TickResult::Closed);
    std::cout<<"tick broker lifecycle checks passed\n";
}

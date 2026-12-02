#include "vcp/tick_broker.hpp"
#include <cstdlib>
#include <iostream>
using namespace vcp;
#define CHECK(x) do { if(!(x)){std::cerr<<"FAILED line "<<__LINE__<<": "<<#x<<'\n';return EXIT_FAILURE;} }while(0)
struct State { TickBroker* broker; unsigned calls=0; TickResult recursive=TickResult::Ok, removal=TickResult::Ok; };
void callback(void* p,Tick t) noexcept {
    auto& s=*static_cast<State*>(p);++s.calls;
    s.recursive=s.broker->dispatch(t);
    s.removal=s.broker->unsubscribe(1);
}
int main(){
    TickBroker b;State a{&b},c{&b};
    CHECK(b.subscribe(0,callback,&a)==TickResult::Invalid);
    CHECK(b.subscribe(1,nullptr,&a)==TickResult::Invalid);
    CHECK(b.subscribe(1,callback,&a)==TickResult::Ok);
    CHECK(b.subscribe(1,callback,&c)==TickResult::Duplicate);
    CHECK(b.subscribe(2,callback,&c)==TickResult::Ok);
    CHECK(b.dispatch({0,1})==TickResult::Invalid);
    CHECK(b.dispatch({1,1})==TickResult::Ok && a.calls==1 && c.calls==1);
    CHECK(a.recursive==TickResult::Busy && a.removal==TickResult::Busy);
    CHECK(b.dispatch({1,1})==TickResult::Stale && a.calls==1);
    CHECK(b.unsubscribe(1)==TickResult::Ok && b.unsubscribe(1)==TickResult::Missing);
    CHECK(b.dispatch({1,2})==TickResult::Ok && a.calls==1 && c.calls==2);
    CHECK(b.dispatch({2,1})==TickResult::Ok && c.calls==3);
    CHECK(b.dispatch({1,99})==TickResult::Stale);
    for(std::uint32_t i=3;i<=17;++i)CHECK(b.subscribe(i,callback,&c)==TickResult::Ok);
    CHECK(b.subscribe(18,callback,&c)==TickResult::Full);
    std::cout<<"tick broker checks passed\n";
}

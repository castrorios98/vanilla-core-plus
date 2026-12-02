#include "test_abi.h"
#include "vcp/tick_broker.hpp"
#include <windows.h>
#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <thread>
namespace {
using namespace vcp;
struct Slot { uint32_t owner=0; VcpTestCallback fn=nullptr; void* context=nullptr; Subscription token{}; };
struct Host {
    explicit Host(uint64_t generation):broker(generation){}
    TickBroker broker;
    const DWORD thread=GetCurrentThreadId();
    std::array<Slot,TickBroker::capacity> slots{};
};
void forward(void* p,Tick t) noexcept {
    const auto& slot=*static_cast<Slot*>(p);
    slot.fn(slot.context,t.epoch,t.sequence);
}
uint32_t VCP_CALL subscribe(void* p,uint32_t id,VcpTestCallback fn,void* context,VcpTestToken* out){
    if(!p || !id || !fn || !out)return VCP_TEST_REJECTED;
    auto& host=*static_cast<Host*>(p);
    if(GetCurrentThreadId()!=host.thread)return VCP_TEST_REJECTED;
    for(auto& s:host.slots)if(!s.owner){
        Subscription token{};
        if(host.broker.subscribe(id,forward,&s,token)!=TickResult::Ok)return VCP_TEST_REJECTED;
        s={id,fn,context,token};*out={token.provider,token.serial};return VCP_TEST_OK;
    }
    return VCP_TEST_REJECTED;
}
uint32_t VCP_CALL unsubscribe(void* p,const VcpTestToken* token){
    if(!p || !token)return VCP_TEST_REJECTED;
    auto& host=*static_cast<Host*>(p);
    if(GetCurrentThreadId()!=host.thread)return VCP_TEST_REJECTED;
    const Subscription key{token->provider,token->serial};
    for(auto& s:host.slots)if(s.owner && sameSubscription(s.token,key)){
        if(host.broker.unsubscribe(key)!=TickResult::Ok)return VCP_TEST_REJECTED;
        s={};return VCP_TEST_OK;
    }
    return VCP_TEST_REJECTED;
}
template<class T>T symbol(HMODULE module,const char* name){
    auto raw=GetProcAddress(module,name);T fn=nullptr;
    static_assert(sizeof(fn)==sizeof(raw),"Windows function pointer size");
    std::memcpy(&fn,&raw,sizeof(fn));return fn;
}
struct Client {
    HMODULE module=nullptr;
    VcpTestAttach attach=nullptr;
    VcpTestDetach detach=nullptr;
    VcpTestCount count=nullptr;
    bool load(const char* path){
        module=LoadLibraryA(path);if(!module)return false;
        attach=symbol<VcpTestAttach>(module,"ClientAttach");
        detach=symbol<VcpTestDetach>(module,"ClientDetach");
        count=symbol<VcpTestCount>(module,"ClientCount");
        return attach && detach && count;
    }
    bool unload(){if(!FreeLibrary(module))return false;module=nullptr;attach=nullptr;detach=nullptr;count=nullptr;return true;}
};
#define CHECK(x) do{if(!(x)){std::cerr<<"FAILED line "<<__LINE__<<": "<<#x<<'\n';return false;}}while(0)

template <typename Operation>
uint32_t callOffOwnerThread(Operation operation) {
    uint32_t result = VCP_TEST_OK;
    std::thread worker([&] { result = operation(); });
    worker.join();
    return result;
}

bool scenario(const char* first,const char* second,uint64_t generation){
    Host host(generation);
    VcpTestApi api{VCP_TEST_ABI,static_cast<uint32_t>(sizeof(VcpTestApi)),&host,subscribe,unsubscribe};
    Client a,b;
    CHECK(a.load(first) && b.load(second));
    CHECK(a.module!=b.module);
    auto bad=api;bad.version=99;
    CHECK(a.attach(&bad,1)==VCP_TEST_REJECTED);
    bad=api;bad.size=0;
    CHECK(a.attach(&bad,1)==VCP_TEST_REJECTED);
    CHECK(a.attach(nullptr,1)==VCP_TEST_REJECTED);
    CHECK(callOffOwnerThread([&] { return a.attach(&api, 1); }) == VCP_TEST_REJECTED);
    for (const auto& slot : host.slots) CHECK(!slot.owner);
    CHECK(a.count() == 0);
    CHECK(a.attach(&api,1)==VCP_TEST_OK);
    CHECK(b.attach(&api,1)==VCP_TEST_REJECTED);
    CHECK(b.attach(&api,2)==VCP_TEST_OK);
    CHECK(host.broker.dispatch({1,1})==TickResult::Ok);
    CHECK(a.count()==1 && b.count()==1);
    CHECK(host.broker.dispatch({1,1})==TickResult::Stale);
    CHECK(a.count()==1 && b.count()==1);
    const auto activeToken = host.slots[0].token;
    CHECK(callOffOwnerThread([&] { return a.detach(); }) == VCP_TEST_REJECTED);
    CHECK(host.slots[0].owner == 1 && sameSubscription(host.slots[0].token, activeToken));
    CHECK(host.broker.dispatch({1,2}) == TickResult::Ok);
    CHECK(a.count() == 2 && b.count() == 2);
    CHECK(host.broker.close()==TickResult::Busy);
    const VcpTestToken old{host.slots[0].token.provider,host.slots[0].token.serial};
    CHECK(a.detach()==VCP_TEST_OK);
    CHECK(a.unload());
    CHECK(host.broker.dispatch({1,3})==TickResult::Ok && b.count()==3);
    CHECK(a.load(first) && a.attach(&api,1)==VCP_TEST_OK);
    CHECK(api.unsubscribe(api.host,&old)==VCP_TEST_REJECTED);
    VcpTestToken foreign{generation+100,host.slots[0].token.serial};
    CHECK(api.unsubscribe(api.host,&foreign)==VCP_TEST_REJECTED);
    CHECK(host.broker.dispatch({2,1})==TickResult::Ok && a.count()==1 && b.count()==4);
    CHECK(b.detach()==VCP_TEST_OK && b.unload());
    CHECK(host.broker.dispatch({2,2})==TickResult::Ok && a.count()==2);
    CHECK(a.detach()==VCP_TEST_OK && a.unload());
    CHECK(host.broker.dispatch({2,3})==TickResult::Ok);
    for(auto& s:host.slots)CHECK(!s.owner);
    CHECK(host.broker.close()==TickResult::Ok);
    CHECK(host.broker.dispatch({2,4})==TickResult::Closed);
    return true;
}
}
int main(int argc,char** argv){
    if(argc!=3)return EXIT_FAILURE;
    if(!scenario(argv[1],argv[2],1) || !scenario(argv[2],argv[1],2))return EXIT_FAILURE;
    std::cout << "Two independent DLLs: both load orders, off-thread rejection, "
                 "owner-thread recovery, detach/reload and duplicate rejection passed\n";
    return EXIT_SUCCESS;
}

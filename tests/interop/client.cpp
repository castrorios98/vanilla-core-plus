#include "test_abi.h"
namespace {
VcpTestApi api{};
uint32_t calls=0;
VcpTestToken token{};
void VCP_CALL onTick(void*,uint64_t,uint64_t){++calls;}
}
extern "C" uint32_t VCP_CALL ClientAttach(const VcpTestApi* candidate,uint32_t id){
    if(token.serial || !id || !candidate || candidate->size!=sizeof(VcpTestApi) ||
       candidate->version!=VCP_TEST_ABI || !candidate->host ||
       !candidate->subscribe || !candidate->unsubscribe)return VCP_TEST_REJECTED;
    VcpTestToken next{};
    if(candidate->subscribe(candidate->host,id,onTick,nullptr,&next)!=VCP_TEST_OK)return VCP_TEST_REJECTED;
    api=*candidate;token=next;calls=0;
    return VCP_TEST_OK;
}
extern "C" uint32_t VCP_CALL ClientDetach(){
    if(!token.serial)return VCP_TEST_REJECTED;
    if(api.unsubscribe(api.host,&token)!=VCP_TEST_OK)return VCP_TEST_REJECTED;
    token={};api={};return VCP_TEST_OK;
}
extern "C" uint32_t VCP_CALL ClientCount(){return calls;}

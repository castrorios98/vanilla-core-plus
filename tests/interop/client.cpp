#include "test_abi.h"
namespace {
VcpTestApi api{};
uint32_t owner=0,calls=0;
void VCP_CALL onTick(void*,uint64_t,uint64_t){++calls;}
}
extern "C" uint32_t VCP_CALL ClientAttach(const VcpTestApi* candidate,uint32_t id){
    if(owner || !id || !candidate || candidate->size!=sizeof(VcpTestApi) ||
       candidate->version!=VCP_TEST_ABI || !candidate->host ||
       !candidate->subscribe || !candidate->unsubscribe)return VCP_TEST_REJECTED;
    if(candidate->subscribe(candidate->host,id,onTick,nullptr)!=VCP_TEST_OK)return VCP_TEST_REJECTED;
    api=*candidate;owner=id;calls=0;
    return VCP_TEST_OK;
}
extern "C" uint32_t VCP_CALL ClientDetach(){
    if(!owner)return VCP_TEST_REJECTED;
    if(api.unsubscribe(api.host,owner)!=VCP_TEST_OK)return VCP_TEST_REJECTED;
    owner=0;api={};return VCP_TEST_OK;
}
extern "C" uint32_t VCP_CALL ClientCount(){return calls;}

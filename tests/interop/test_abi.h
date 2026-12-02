#pragma once
// Experimental TEST-ONLY ABI. No production export, GTA address or loader hook.
// Same process, same thread, explicit detach before FreeLibrary.
// All callbacks and API implementations must return normally, never throw.
#include <stdint.h>
#if defined(_WIN32)
#define VCP_CALL __cdecl
#else
#define VCP_CALL
#endif
#ifdef __cplusplus
extern "C" {
#endif
enum { VCP_TEST_ABI=2, VCP_TEST_OK=0, VCP_TEST_REJECTED=1 };
typedef void (VCP_CALL *VcpTestCallback)(void*,uint64_t,uint64_t);
typedef struct VcpTestToken { uint64_t provider; uint64_t serial; } VcpTestToken;
typedef uint32_t (VCP_CALL *VcpTestSubscribe)(void*,uint32_t,VcpTestCallback,void*,VcpTestToken*);
typedef uint32_t (VCP_CALL *VcpTestUnsubscribe)(void*,const VcpTestToken*);
typedef struct VcpTestApi {
    uint32_t version;
    uint32_t size;
    void* host;
    VcpTestSubscribe subscribe;
    VcpTestUnsubscribe unsubscribe;
} VcpTestApi;
typedef uint32_t (VCP_CALL *VcpTestAttach)(const VcpTestApi*,uint32_t);
typedef uint32_t (VCP_CALL *VcpTestDetach)(void);
typedef uint32_t (VCP_CALL *VcpTestCount)(void);
#ifdef __cplusplus
}
#endif

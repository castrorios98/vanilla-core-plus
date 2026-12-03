#pragma once

#include <stdint.h>

#ifdef _WIN32
#define VCP_COMPAT_CALL __cdecl
#else
#define VCP_COMPAT_CALL
#endif

/* Experimental, trusted same-process ABI, never exported by the Core ASI.
   Callbacks must return normally. Detach before unloading a client. */
enum {
    VCP_COMPAT_VERSION = 3,
    VCP_COMPAT_OK = 0,
    VCP_COMPAT_REJECTED = 1,
    VCP_COMPAT_TICK = 0,
    VCP_COMPAT_RADAR_MAP = 1,
    VCP_COMPAT_RADAR_MINIMAP = 2,
    VCP_COMPAT_RESTART = 3,
    VCP_COMPAT_SITE_COUNT = 4,
    VCP_COMPAT_ALL_SITES = (1u << VCP_COMPAT_SITE_COUNT) - 1u
};

typedef struct VcpCompatToken {
    uint64_t provider;
    uint64_t serial;
} VcpCompatToken;

typedef void (VCP_COMPAT_CALL *VcpCompatCallback)(
    void*, uint32_t site, uint64_t epoch, uint64_t sequence);
typedef uint32_t (VCP_COMPAT_CALL *VcpCompatSubscribe)(
    void*, uint32_t site, uint32_t owner, VcpCompatCallback, void*, VcpCompatToken*);
typedef uint32_t (VCP_COMPAT_CALL *VcpCompatUnsubscribe)(void*, VcpCompatToken);
typedef void (VCP_COMPAT_CALL *VcpCompatTrace)(
    void*, uint32_t owner, uint32_t site, uint64_t epoch, uint64_t sequence);

typedef struct VcpCompatApi {
    uint32_t version;
    uint32_t size;
    uint32_t sites;
    uint64_t generation;
    void* host;
    VcpCompatSubscribe subscribe;
    VcpCompatUnsubscribe unsubscribe;
    VcpCompatTrace trace;
} VcpCompatApi;

typedef uint32_t (VCP_COMPAT_CALL *VcpCompatAttach)(
    const VcpCompatApi*, uint32_t owner, uint32_t site);
typedef uint32_t (VCP_COMPAT_CALL *VcpCompatDetach)(uint32_t site);

static inline int vcpCompatApiUsableFor(const VcpCompatApi* api, uint32_t required) {
    return api && api->version == VCP_COMPAT_VERSION && api->size >= sizeof(VcpCompatApi) &&
           (api->sites & required) == required &&
           api->generation && api->host && api->subscribe && api->unsubscribe && api->trace;
}

static inline int vcpCompatApiUsable(const VcpCompatApi* api) {
    return vcpCompatApiUsableFor(api, VCP_COMPAT_ALL_SITES);
}

#ifndef VCP_PRIVATE_TRAFFIC_ABI_H
#define VCP_PRIVATE_TRAFFIC_ABI_H

#include "vcp/compat_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VCP_COOP_QUERY_SYMBOL "VcpCoopQuery"
#define VCP_COOP_FIXTURE_CONFIGURE_SYMBOL "VcpCoopFixtureConfigure"
#define VCP_COOP_MAJOR 1u
#define VCP_COOP_MINOR 0u

enum {
    VCP_COOP_SESSION_START = 1,
    VCP_COOP_RESTART = 2,
    VCP_COOP_TICK = 3,
    VCP_COOP_ALL_ROUTES = 31
};

#pragma pack(push, 8)
typedef struct VcpCoopGrant {
    uint64_t instance;
    uint64_t profile;
    uint64_t generation;
    uint64_t revision;
    uint64_t chain;
    uint64_t publisher;
    uint32_t project;
    uint32_t coverage;
} VcpCoopGrant;

typedef struct VcpCoopLease {
    uint64_t generation;
    uint64_t publisher;
} VcpCoopLease;

typedef struct VcpCoopEvent {
    uint32_t struct_size;
    uint32_t kind;
    uint64_t generation;
    uint64_t epoch;
    uint64_t sequence;
    uint64_t frame;
} VcpCoopEvent;

/* In-process cooperative ABI. All buffers must be addressable and correctly
 * aligned. Only the owner thread may operate a lease. Calls and delivery are
 * synchronous and callbacks must not block, throw, unload, or reenter.
 * The callback and userdata stay alive until detach confirms retirement.
 * Frame is a nonzero monotone dispatcher identity, including across restarts. */
typedef void (VCP_ABI_CALL *VcpCoopCallback)(void*, const VcpCoopEvent*);

typedef struct VcpCoopLink {
    uint32_t struct_size;
    uint32_t reserved;
    VcpCoopGrant grant;
    VcpCoopCallback callback;
    void* userdata;
} VcpCoopLink;

typedef VcpAbiResult (VCP_ABI_CALL *VcpCoopLinkFn)(
    const VcpCoopLink*, uint32_t, VcpCoopLease*, uint32_t);
typedef VcpAbiResult (VCP_ABI_CALL *VcpCoopLeaseFn)(VcpCoopLease);
typedef VcpAbiResult (VCP_ABI_CALL *VcpCoopObserveFn)(
    VcpCoopLease, uint64_t profile, uint64_t revision, uint64_t chain);
typedef VcpAbiResult (VCP_ABI_CALL *VcpCoopFrameFn)(VcpCoopLease, uint64_t frame);

typedef struct VcpCoopApi {
    uint32_t struct_size;
    uint32_t major;
    uint32_t minor;
    uint32_t reserved;
    VcpCoopLinkFn link;
    VcpCoopObserveFn observe;
    VcpCoopLeaseFn restart_notice;
    VcpCoopLeaseFn world_usable;
    VcpCoopFrameFn tick;
    VcpCoopLeaseFn revoke;
    VcpCoopLeaseFn detach;
} VcpCoopApi;
#pragma pack(pop)

typedef VcpAbiResult (VCP_ABI_CALL *VcpCoopQueryFn)(
    uint32_t major, uint32_t min_minor, VcpCoopApi*, uint32_t);

/* Host fixture only. Configure an immutable synthetic manifest once while
 * idle. The production ASI has neither this export nor the private query. */
typedef VcpAbiResult (VCP_ABI_CALL *VcpCoopFixtureConfigureFn)(const VcpCoopGrant*, uint32_t);

#ifdef __cplusplus
}
static_assert(sizeof(VcpCoopGrant) == 56 && sizeof(VcpCoopLease) == 16);
static_assert(sizeof(VcpCoopEvent) == 40 && sizeof(VcpCoopLink) == 72);
static_assert(sizeof(VcpCoopApi) == 44 && offsetof(VcpCoopApi, link) == 16);
static_assert(offsetof(VcpCoopLink, grant) == 8 && offsetof(VcpCoopLink, callback) == 64);
#else
_Static_assert(sizeof(VcpCoopGrant) == 56 && sizeof(VcpCoopLease) == 16, "Grant/lease layout");
_Static_assert(sizeof(VcpCoopEvent) == 40 && sizeof(VcpCoopLink) == 72, "Event/link layout");
_Static_assert(sizeof(VcpCoopApi) == 44 && offsetof(VcpCoopApi, link) == 16, "API layout");
_Static_assert(offsetof(VcpCoopLink, grant) == 8 && offsetof(VcpCoopLink, callback) == 64, "Link offsets");
#endif

#endif

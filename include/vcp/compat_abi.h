#ifndef VCP_COMPAT_ABI_H
#define VCP_COMPAT_ABI_H

#include <stddef.h>
#include <stdint.h>

#if !defined(_WIN32) || !(defined(_M_IX86) || defined(__i386__)) || UINTPTR_MAX != UINT32_MAX
#error Vanilla Plus ABI v1 requires Win32 x86.
#endif

#define VCP_ABI_CALL __cdecl
#define VCP_ABI_QUERY_SYMBOL "VanillaPlus_QueryAbi"
#define VCP_ABI_MAJOR 1u
#define VCP_ABI_MINOR 0u

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32_t VcpAbiResult;
enum {
    VCP_ABI_OK = 0,
    VCP_ABI_INVALID = 1,
    VCP_ABI_BUFFER_TOO_SMALL = 2,
    VCP_ABI_VERSION = 3,
    VCP_ABI_ABSENT = 4,
    VCP_ABI_AMBIGUOUS = 5,
    VCP_ABI_UNSUPPORTED = 6,
    VCP_ABI_STALE = 7,
    VCP_ABI_BUSY = 8,
    VCP_ABI_WRONG_THREAD = 9,
    VCP_ABI_DUPLICATE = 10,
    VCP_ABI_CAPACITY = 11,
    VCP_ABI_CONFLICT = 12,
    VCP_ABI_REJECTED = 13
};

enum {
    VCP_ABI_TICK = 0,
    VCP_ABI_RADAR_MAP = 1,
    VCP_ABI_RADAR_MINIMAP = 2,
    VCP_ABI_RESTART = 3,
    VCP_ABI_SITE_COUNT = 4,
    VCP_ABI_CAP_TICK = 1u << VCP_ABI_TICK,
    VCP_ABI_CAP_RADAR_MAP = 1u << VCP_ABI_RADAR_MAP,
    VCP_ABI_CAP_RADAR_MINIMAP = 1u << VCP_ABI_RADAR_MINIMAP,
    VCP_ABI_CAP_RESTART = 1u << VCP_ABI_RESTART,
    VCP_ABI_CAP_ALL_V1 = (1u << VCP_ABI_SITE_COUNT) - 1u
};

#pragma pack(push, 8)
typedef struct VcpAbiProviderV1 {
    uint32_t struct_size;
    uint32_t reserved;
    uint64_t generation;
    uint32_t capabilities;
    uint32_t negotiated;
} VcpAbiProviderV1;

typedef struct VcpAbiSubscriptionV1 {
    uint64_t generation;
    uint64_t serial;
} VcpAbiSubscriptionV1;

typedef struct VcpAbiEventV1 {
    uint32_t struct_size;
    uint32_t site;
    uint64_t epoch;
    uint64_t sequence;
} VcpAbiEventV1;

typedef void (VCP_ABI_CALL *VcpAbiCallbackV1)(void*, const VcpAbiEventV1*);

typedef struct VcpAbiSubscribeV1 {
    uint32_t struct_size;
    uint32_t reserved;
    uint64_t generation;
    uint32_t site;
    uint32_t consumer;
    VcpAbiCallbackV1 callback;
    void* userdata;
} VcpAbiSubscribeV1;

typedef VcpAbiResult (VCP_ABI_CALL *VcpAbiDiscoverV1)(
    uint32_t required, uint32_t optional, VcpAbiProviderV1* out, uint32_t out_size);
typedef VcpAbiResult (VCP_ABI_CALL *VcpAbiRegisterV1)(
    const VcpAbiSubscribeV1* request, VcpAbiSubscriptionV1* out, uint32_t out_size);
typedef VcpAbiResult (VCP_ABI_CALL *VcpAbiUnregisterV1)(const VcpAbiSubscriptionV1* token);

typedef struct VcpAbiTableV1 {
    uint32_t struct_size;
    uint32_t major;
    uint32_t minor;
    uint32_t reserved;
    VcpAbiDiscoverV1 discover;
    VcpAbiRegisterV1 subscribe;
    VcpAbiUnregisterV1 unsubscribe;
} VcpAbiTableV1;
#pragma pack(pop)

typedef VcpAbiResult (VCP_ABI_CALL *VcpAbiQuery)(
    uint32_t major, uint32_t min_minor, VcpAbiTableV1* out, uint32_t out_size);

#ifdef __cplusplus
}
#define VCP_ABI_ASSERT(condition) static_assert(condition, #condition)
#else
#define VCP_ABI_ASSERT(condition) _Static_assert(condition, #condition)
#endif

VCP_ABI_ASSERT(sizeof(VcpAbiResult) == 4);
VCP_ABI_ASSERT(sizeof(VcpAbiTableV1) == 28);
VCP_ABI_ASSERT(offsetof(VcpAbiTableV1, major) == 4);
VCP_ABI_ASSERT(offsetof(VcpAbiTableV1, minor) == 8);
VCP_ABI_ASSERT(offsetof(VcpAbiTableV1, reserved) == 12);
VCP_ABI_ASSERT(offsetof(VcpAbiTableV1, discover) == 16);
VCP_ABI_ASSERT(offsetof(VcpAbiTableV1, subscribe) == 20);
VCP_ABI_ASSERT(offsetof(VcpAbiTableV1, unsubscribe) == 24);
VCP_ABI_ASSERT(sizeof(VcpAbiProviderV1) == 24);
VCP_ABI_ASSERT(offsetof(VcpAbiProviderV1, generation) == 8);
VCP_ABI_ASSERT(offsetof(VcpAbiProviderV1, capabilities) == 16);
VCP_ABI_ASSERT(offsetof(VcpAbiProviderV1, negotiated) == 20);
VCP_ABI_ASSERT(sizeof(VcpAbiSubscriptionV1) == 16);
VCP_ABI_ASSERT(offsetof(VcpAbiSubscriptionV1, serial) == 8);
VCP_ABI_ASSERT(sizeof(VcpAbiEventV1) == 24);
VCP_ABI_ASSERT(offsetof(VcpAbiEventV1, site) == 4);
VCP_ABI_ASSERT(offsetof(VcpAbiEventV1, epoch) == 8);
VCP_ABI_ASSERT(offsetof(VcpAbiEventV1, sequence) == 16);
VCP_ABI_ASSERT(sizeof(VcpAbiSubscribeV1) == 32);
VCP_ABI_ASSERT(offsetof(VcpAbiSubscribeV1, generation) == 8);
VCP_ABI_ASSERT(offsetof(VcpAbiSubscribeV1, site) == 16);
VCP_ABI_ASSERT(offsetof(VcpAbiSubscribeV1, consumer) == 20);
VCP_ABI_ASSERT(offsetof(VcpAbiSubscribeV1, callback) == 24);
VCP_ABI_ASSERT(offsetof(VcpAbiSubscribeV1, userdata) == 28);

#undef VCP_ABI_ASSERT
#endif

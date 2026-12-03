#pragma once

#include "abi.h"

/* Test observer ABI. All functions are called serially on the host thread.
   Snapshot is written only when the caller supplies a full writable buffer. */
typedef struct VcpConsumerSnapshot {
    uint32_t owner;
    uint32_t sites;
    uint64_t epoch;
    uint64_t transient;
    uint32_t ticks;
    uint32_t restarts;
    uint32_t mapCallbacks;
    uint32_t minimapCallbacks;
    uint32_t draws;
} VcpConsumerSnapshot;

typedef uint32_t (VCP_COMPAT_CALL *VcpConsumerAttach)(const VcpCompatApi*, uint64_t);
typedef uint32_t (VCP_COMPAT_CALL *VcpConsumerDetach)(void);
typedef uint32_t (VCP_COMPAT_CALL *VcpConsumerRead)(VcpConsumerSnapshot*, uint32_t);

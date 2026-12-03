#pragma once

#include "vcp/compat_abi.h"

// Host-only control surface. Call serially on the owner thread, outside dispatch.
struct TrafficPassiveSnapshot {
    uint64_t epoch;
    uint64_t last_tick;
    uint64_t ticks;
    uint32_t active;
};

using TrafficPassiveAttach = VcpAbiResult (VCP_ABI_CALL *)(VcpAbiQuery);
using TrafficPassiveDetach = VcpAbiResult (VCP_ABI_CALL *)();
using TrafficPassiveRead = void (VCP_ABI_CALL *)(TrafficPassiveSnapshot*);

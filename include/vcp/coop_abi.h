#pragma once

#include <cstdint>

#ifdef __cplusplus
extern "C" {
#endif

#define VCP_COOP_MAJOR 1u
#define VCP_COOP_MINOR 0u

enum {
    VCP_COOP_SESSION_START = 1,
    VCP_COOP_RESTART = 2,
    VCP_COOP_TICK = 3,
    VCP_COOP_ALL_ROUTES = 31
};

#pragma pack(push, 8)
typedef struct VcpCoopEvent {
    std::uint32_t struct_size;
    std::uint32_t kind;
    std::uint64_t generation;
    std::uint64_t epoch;
    std::uint64_t sequence;
    std::uint64_t frame;
} VcpCoopEvent;
#pragma pack(pop)

#ifdef __cplusplus
}
static_assert(sizeof(VcpCoopEvent) == 40, "VcpCoopEvent layout");
static_assert(offsetof(VcpCoopEvent, struct_size) == 0, "struct_size offset");
static_assert(offsetof(VcpCoopEvent, kind) == 4, "kind offset");
static_assert(offsetof(VcpCoopEvent, generation) == 8, "generation offset");
static_assert(offsetof(VcpCoopEvent, epoch) == 16, "epoch offset");
static_assert(offsetof(VcpCoopEvent, sequence) == 24, "sequence offset");
static_assert(offsetof(VcpCoopEvent, frame) == 32, "frame offset");
#else
_Static_assert(sizeof(VcpCoopEvent) == 40, "VcpCoopEvent layout");
_Static_assert(offsetof(VcpCoopEvent, struct_size) == 0, "struct_size offset");
_Static_assert(offsetof(VcpCoopEvent, kind) == 4, "kind offset");
_Static_assert(offsetof(VcpCoopEvent, generation) == 8, "generation offset");
_Static_assert(offsetof(VcpCoopEvent, epoch) == 16, "epoch offset");
_Static_assert(offsetof(VcpCoopEvent, sequence) == 24, "sequence offset");
_Static_assert(offsetof(VcpCoopEvent, frame) == 32, "frame offset");
#endif
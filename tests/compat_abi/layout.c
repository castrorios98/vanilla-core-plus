#pragma pack(push, 1)
#include "vcp/compat_abi.h"
struct PackProbe { char narrow; uint32_t wide; };
_Static_assert(offsetof(struct PackProbe, wide) == 1, "header restores caller packing");
_Static_assert(VCP_ABI_PROJECT_CORE_PLUS == 1 && VCP_ABI_PROJECT_TRAFFIC_AI == 2 &&
               VCP_ABI_PROJECT_GAS_STATION == 3 && VCP_ABI_PROJECT_GPS == 4 &&
               VCP_ABI_PROJECT_POLICE_AI == 5 && VCP_ABI_PROJECT_CAR_OWNER == 6 &&
               VCP_ABI_PROJECT_VEHICLE_PHYSICS == 7 && VCP_ABI_PROJECT_RADAR_PLUS == 8 &&
               VCP_ABI_PROJECT_GRAPHICS_PLUS == 9, "ABI project IDs are permanent");
#pragma pack(pop)

static VcpAbiResult VCP_ABI_CALL register_probe(const VcpAbiSubscribeV1* args,
                                               VcpAbiSubscriptionV1* result,
                                               uint32_t capacity) {
    return args && result && capacity == sizeof(*result) ? VCP_ABI_OK : VCP_ABI_INVALID;
}

int main(void) {
    const VcpAbiRegisterV1 subscribe = register_probe;
    VcpAbiSubscribeV1 prefix = {sizeof(prefix), 0, 1, VCP_ABI_TICK, 7, NULL, NULL};
    VcpAbiSubscriptionV1 token = {0, 0};
    return subscribe(&prefix, &token, sizeof(token)) == VCP_ABI_OK ? 0 : 1;
}

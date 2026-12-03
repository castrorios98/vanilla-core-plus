#pragma pack(push, 1)
#include "vcp/compat_abi.h"
struct PackProbe { char narrow; uint32_t wide; };
_Static_assert(offsetof(struct PackProbe, wide) == 1, "header restores caller packing");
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

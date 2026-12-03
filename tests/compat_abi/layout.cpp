#include "vcp/compat_abi.h"

#include <type_traits>

static_assert(std::is_standard_layout_v<VcpAbiTableV1>);
static_assert(std::is_trivially_copyable_v<VcpAbiTableV1_1>);
static_assert(std::is_trivially_copyable_v<VcpAbiProviderV1>);
static_assert(std::is_trivially_copyable_v<VcpAbiSubscriptionV1>);
static_assert(std::is_standard_layout_v<VcpAbiEventV1>);
static_assert(std::is_standard_layout_v<VcpAbiSubscribeV1>);

int main() {
    return (VCP_ABI_CAP_TICK | VCP_ABI_CAP_RADAR_MAP | VCP_ABI_CAP_RADAR_MINIMAP |
            VCP_ABI_CAP_RESTART) == VCP_ABI_CAP_ALL_V1 ? 0 : 1;
}

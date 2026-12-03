#pragma once

#include "consumer_abi.h"

#include <array>

namespace vcp::compat {

struct ConsumerProfile {
    const char* name;
    uint32_t required;
    uint32_t optional;
};

constexpr uint32_t siteBit(uint32_t site) noexcept { return 1u << site; }
constexpr uint32_t processing = siteBit(VCP_COMPAT_TICK) | siteBit(VCP_COMPAT_RESTART);
constexpr uint32_t map = siteBit(VCP_COMPAT_RADAR_MAP);
constexpr uint32_t minimap = siteBit(VCP_COMPAT_RADAR_MINIMAP);

inline constexpr std::array<ConsumerProfile, 5> consumerProfiles{{
    {"Traffic AI", processing, 0},
    {"Gas Station", processing, map | minimap},
    {"GPS", processing | minimap, map},
    {"Police AI", processing, 0},
    {"Car Owner", processing, 0},
}};

} // namespace vcp::compat

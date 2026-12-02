#pragma once

#include <cstdint>

namespace vcp {

enum class BootstrapStatus : std::uint32_t {
    NotRun,
    InProgress,
    UnrecognizedBuild,
    InspectionFailed,
};

} // namespace vcp

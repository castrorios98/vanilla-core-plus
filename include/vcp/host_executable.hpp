#pragma once

#include "vcp/pe_image.hpp"

#include <cstdint>

namespace vcp {

enum class HostReadError : std::uint8_t {
    None,
    PathUnavailable,
    FileOpenFailed,
    InvalidFileSize,
    MappingFailed,
    InvalidPeImage,
};

struct HostInspection {
    HostReadError error{HostReadError::PathUnavailable};
    PeInspection pe{};

    explicit operator bool() const noexcept {
        return error == HostReadError::None;
    }
};

HostInspection inspectHostExecutable() noexcept;

} // namespace vcp

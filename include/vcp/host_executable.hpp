#pragma once

#include "vcp/pe_image.hpp"

#include <cstdint>

namespace vcp {

enum class HostReadError : std::uint8_t {
    None,
    PathUnavailable,
    FileOpenFailed,
    InvalidFileSize,
    MappingFailed, // retained historical enum value; no longer emitted
    InvalidPeImage,
    AllocationFailed,
    FileReadFailed,
};

struct HostInspection {
    HostReadError error{HostReadError::PathUnavailable};
    PeInspection pe{};

    explicit operator bool() const noexcept {
        return error == HostReadError::None;
    }
};

// Internal read-only file inspector. Not exported by the ASI.
HostInspection inspectExecutableFile(const wchar_t* path) noexcept;
HostInspection inspectHostExecutable() noexcept;

} // namespace vcp

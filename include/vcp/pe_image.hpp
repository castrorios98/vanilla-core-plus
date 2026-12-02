#pragma once

#include "vcp/executable_identity.hpp"

#include <cstdint>
#include <string_view>

namespace vcp {

enum class PeImageError : std::uint8_t {
    None,
    TruncatedDosHeader,
    InvalidDosSignature,
    InvalidNtOffset,
    TruncatedNtHeaders,
    InvalidPeSignature,
    UnsupportedMachine,
    InvalidSectionCount,
    TruncatedOptionalHeader,
    UnsupportedOptionalHeader,
    InvalidImageSize,
    InvalidHeadersSize,
    TruncatedSectionTable,
    HashFailure,
};

struct PeInspection {
    PeImageError error{PeImageError::TruncatedDosHeader};
    ExecutableFingerprint fingerprint{};

    explicit operator bool() const noexcept {
        return error == PeImageError::None;
    }
};

PeInspection inspectPe32(std::string_view image) noexcept;

} // namespace vcp

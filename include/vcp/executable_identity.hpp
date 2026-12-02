#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace vcp {

constexpr std::uint16_t kPeMachineI386 = 0x014c;

struct ExecutableFingerprint {
    std::uint16_t machine{0};
    std::uint32_t pe_timestamp{0};
    std::uint32_t image_size{0};
    std::uint32_t checksum{0};
    std::array<std::uint8_t, 32> sha256{};
};

struct SupportedBuild {
    const char* name{nullptr};
    ExecutableFingerprint fingerprint{};
};

bool matchesFingerprint(const ExecutableFingerprint& observed,
                        const SupportedBuild& supported) noexcept;

const SupportedBuild* findSupportedBuild(const ExecutableFingerprint& observed,
                                         const SupportedBuild* supported,
                                         std::size_t supported_count) noexcept;

} // namespace vcp

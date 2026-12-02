#pragma once

#include <array>
#include <cstdint>
#include <string_view>

namespace vcp {

using Sha256Digest = std::array<std::uint8_t, 32>;

bool sha256(std::string_view input, Sha256Digest& digest) noexcept;

} // namespace vcp

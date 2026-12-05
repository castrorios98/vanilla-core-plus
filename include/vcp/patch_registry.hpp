#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string_view>

namespace vcp {

enum class ClaimResult {
    Reserved,
    Duplicate,
    Conflict,
    Full,
    Invalid,
};

class PatchRegistry {
public:
    static constexpr std::size_t kCapacity = 64;

    ClaimResult reserve(std::uintptr_t address, std::size_t length,
                        std::string_view patch_id,
                        std::string_view owner) noexcept;
    // Gives back a claim this owner holds, so a failed or rolled-back install
    // does not block the site for the rest of the process.
    bool release(std::uintptr_t address, std::string_view patch_id,
                 std::string_view owner) noexcept;
    std::size_t size() const noexcept;

private:
    struct Claim {
        std::uintptr_t address{0};
        std::size_t length{0};
        std::array<char, 64> patch_id{};
        std::array<char, 64> owner{};
    };

    mutable std::mutex mutex_{};
    std::array<Claim, kCapacity> claims_{};
    std::size_t count_{0};
};

} // namespace vcp

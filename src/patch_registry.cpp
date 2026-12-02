#include "vcp/patch_registry.hpp"

#include <cstring>

namespace vcp {
namespace {

bool copyIdentifier(std::string_view value, std::array<char, 64>& destination) noexcept {
    if (value.empty() || value.size() >= destination.size()) {
        return false;
    }
    std::memcpy(destination.data(), value.data(), value.size());
    destination[value.size()] = '\0';
    return true;
}

bool equals(const std::array<char, 64>& stored, std::string_view value) noexcept {
    const auto length = std::strlen(stored.data());
    return length == value.size() &&
           std::memcmp(stored.data(), value.data(), value.size()) == 0;
}

} // namespace

ClaimResult PatchRegistry::reserve(std::uintptr_t address, std::string_view patch_id,
                                  std::string_view owner) noexcept {
    if (address == 0 || patch_id.empty() || owner.empty() ||
        patch_id.size() >= Claim{}.patch_id.size() ||
        owner.size() >= Claim{}.owner.size()) {
        return ClaimResult::Invalid;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    for (std::size_t index = 0; index < count_; ++index) {
        const auto& claim = claims_[index];
        if (claim.address == address && equals(claim.patch_id, patch_id) &&
            equals(claim.owner, owner)) {
            return ClaimResult::Duplicate;
        }
        if (claim.address == address || equals(claim.patch_id, patch_id)) {
            return ClaimResult::Conflict;
        }
    }

    if (count_ == kCapacity) {
        return ClaimResult::Full;
    }
    auto& claim = claims_[count_];
    claim.address = address;
    if (!copyIdentifier(patch_id, claim.patch_id) || !copyIdentifier(owner, claim.owner)) {
        return ClaimResult::Invalid;
    }
    ++count_;
    return ClaimResult::Reserved;
}

std::size_t PatchRegistry::size() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return count_;
}

} // namespace vcp

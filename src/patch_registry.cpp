#include "vcp/patch_registry.hpp"

#include <cstring>
#include <limits>

namespace vcp {
namespace {

bool copyIdentifier(std::string_view value, std::array<char, 64>& destination) noexcept {
    if (value.empty() || value.size() >= destination.size() ||
        value.find('\0') != std::string_view::npos) {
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

ClaimResult PatchRegistry::reserve(std::uintptr_t address, std::size_t length,
                                  std::string_view patch_id,
                                  std::string_view owner) noexcept {
    if (address == 0 || length == 0 ||
        length > std::numeric_limits<std::uintptr_t>::max() - address ||
        patch_id.empty() || owner.empty() ||
        patch_id.size() >= Claim{}.patch_id.size() ||
        owner.size() >= Claim{}.owner.size() ||
        patch_id.find('\0') != std::string_view::npos ||
        owner.find('\0') != std::string_view::npos) {
        return ClaimResult::Invalid;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    const auto end = address + length;
    for (std::size_t index = 0; index < count_; ++index) {
        const auto& claim = claims_[index];
        const auto claimEnd = claim.address + claim.length;
        if (claim.address == address && claim.length == length &&
            equals(claim.patch_id, patch_id) &&
            equals(claim.owner, owner)) {
            return ClaimResult::Duplicate;
        }
        const bool overlaps = address < claimEnd && claim.address < end;
        if (overlaps || equals(claim.patch_id, patch_id)) {
            return ClaimResult::Conflict;
        }
    }

    if (count_ == kCapacity) {
        return ClaimResult::Full;
    }
    Claim claim{};
    claim.address = address;
    claim.length = length;
    if (!copyIdentifier(patch_id, claim.patch_id) ||
        !copyIdentifier(owner, claim.owner)) {
        return ClaimResult::Invalid;
    }
    claims_[count_] = claim;
    ++count_;
    return ClaimResult::Reserved;
}

bool PatchRegistry::release(std::uintptr_t address, std::string_view patch_id,
                           std::string_view owner) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    for (std::size_t index = 0; index < count_; ++index) {
        const auto& claim = claims_[index];
        if (claim.address != address || !equals(claim.patch_id, patch_id) ||
            !equals(claim.owner, owner)) {
            continue;
        }
        claims_[index] = claims_[count_ - 1];
        claims_[count_ - 1] = Claim{};
        --count_;
        return true;
    }
    return false;
}

std::size_t PatchRegistry::size() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return count_;
}

} // namespace vcp

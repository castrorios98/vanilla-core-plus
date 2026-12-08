#include "vcp/native_binding.hpp"

#include <algorithm>
#include <cstring>
#include <string_view>

namespace vcp {
namespace {

constexpr std::string_view kOwner = "VanillaCorePlus";

struct BindingOperation {
    bool& busy;
    explicit BindingOperation(bool& flag) : busy(flag) { busy = true; }
    ~BindingOperation() { busy = false; }
};

bool sameBytes(const std::uint8_t* left, const std::uint8_t* right,
               std::size_t length) noexcept {
    return std::memcmp(left, right, length) == 0;
}

} // namespace

NativeStatus NativeBinding::admit(const SupportedBuild& expected,
                                 const ExecutableFingerprint& observed,
                                 SignatureAccreditation accreditation) noexcept {
    if (quarantined_) return NativeStatus::Quarantined;
    if (installed_ || busy_) return NativeStatus::OwnershipConflict;
    admitted_ = accreditation.accredited && accreditation.profile_id != 0 &&
                observed.machine == kPeMachineI386 && observed.image_size != 0 &&
                std::any_of(observed.sha256.begin(), observed.sha256.end(),
                            [](std::uint8_t byte) { return byte != 0; }) &&
                matchesFingerprint(observed, expected);
    return admitted_ ? NativeStatus::Ok : NativeStatus::NotAdmitted;
}

NativeStatus NativeBinding::releaseClaim(NativeStatus status) noexcept {
    if (!registry_->release(address_, patch_id_, kOwner)) {
        quarantined_ = true;
        return NativeStatus::Quarantined;
    }
    installed_ = false;
    memory_ = nullptr;
    registry_ = nullptr;
    return status;
}

NativeStatus NativeBinding::install(NativeMemory& memory, PatchRegistry& registry,
                                   const NativeSite& site) noexcept {
    if (quarantined_) return NativeStatus::Quarantined;
    if (installed_ || busy_) return NativeStatus::OwnershipConflict;
    if (!admitted_) return NativeStatus::NotAdmitted;
    if (site.address == 0 || site.length == 0 || site.length > kMaxPatchBytes ||
        site.expected == nullptr || site.replacement == nullptr || site.patch_id == nullptr) {
        return NativeStatus::InvalidSite;
    }
    const std::string_view id(site.patch_id);
    if (id.empty() || id.size() >= sizeof(patch_id_)) return NativeStatus::InvalidSite;

    const BindingOperation operation(busy_);
    if (registry.reserve(site.address, site.length, id, kOwner) != ClaimResult::Reserved) {
        return NativeStatus::OwnershipConflict;
    }

    address_ = site.address;
    length_ = site.length;
    std::memcpy(patch_id_, id.data(), id.size());
    patch_id_[id.size()] = '\0';
    std::memcpy(replacement_, site.replacement, length_);
    std::uint8_t expected[kMaxPatchBytes]{};
    std::memcpy(expected, site.expected, length_);
    registry_ = &registry;
    memory_ = &memory;

    if (!memory.read(address_, original_, length_)) return releaseClaim(NativeStatus::ReadFailed);
    if (!sameBytes(original_, expected, length_)) {
        return releaseClaim(NativeStatus::ExpectedBytesMismatch);
    }
    const bool wrote = memory.write(address_, replacement_, length_);
    std::uint8_t observed[kMaxPatchBytes]{};
    if (memory.read(address_, observed, length_)) {
        if (wrote && sameBytes(observed, replacement_, length_)) {
            installed_ = true;
            return NativeStatus::Ok;
        }
        if (!wrote && sameBytes(observed, original_, length_)) {
            return releaseClaim(NativeStatus::WriteFailed);
        }
    }
    // Ownership cannot be established after a partial or unverified write.
    // Keep the range reserved and never try to overwrite potentially foreign bytes.
    quarantined_ = true;
    return NativeStatus::Quarantined;
}

NativeStatus NativeBinding::uninstall(NativeMemory& memory) noexcept {
    if (quarantined_) return NativeStatus::Quarantined;
    if (busy_) return NativeStatus::OwnershipConflict;
    if (!installed_ || memory_ != &memory) return NativeStatus::NotInstalled;

    const BindingOperation operation(busy_);
    std::uint8_t current[kMaxPatchBytes]{};
    if (!memory.read(address_, current, length_)) return NativeStatus::ReadFailed;
    if (!sameBytes(current, replacement_, length_)) return NativeStatus::ForeignModification;

    const bool wrote = memory.write(address_, original_, length_);
    if (memory.read(address_, current, length_)) {
        if (wrote && sameBytes(current, original_, length_)) return releaseClaim(NativeStatus::Ok);
        if (!wrote && sameBytes(current, replacement_, length_)) return NativeStatus::WriteFailed;
    }
    quarantined_ = true;
    return NativeStatus::Quarantined;
}

} // namespace vcp

#include "vcp/native_binding.hpp"

#include <cstring>
#include <string_view>

namespace vcp {
namespace {

constexpr std::string_view kOwner = "VanillaCorePlus";

bool sameBytes(const std::uint8_t* left, const std::uint8_t* right,
               std::size_t length) noexcept {
    return left != nullptr && right != nullptr && std::memcmp(left, right, length) == 0;
}

} // namespace

NativeStatus NativeBinding::admit(const SupportedBuild& expected,
                                 const ExecutableFingerprint& observed,
                                 SignatureAccreditation accreditation) noexcept {
    if (!accreditation.accredited || accreditation.profile_id == 0) {
        return NativeStatus::NotAdmitted;
    }
    if (!matchesFingerprint(observed, expected)) {
        return NativeStatus::NotAdmitted;
    }
    expected_ = expected;
    admitted_ = true;
    installed_ = false;
    memory_ = nullptr;
    return NativeStatus::Ok;
}

NativeStatus NativeBinding::install(NativeMemory& memory, PatchRegistry& registry,
                                   const NativeSite& site) noexcept {
    if (!admitted_) {
        return NativeStatus::NotAdmitted;
    }
    if (installed_) {
        return NativeStatus::OwnershipConflict; // one site per binding
    }
    if (site.address == 0 || site.length == 0 || site.length > kMaxPatchBytes ||
        site.expected == nullptr || site.replacement == nullptr ||
        site.patch_id == nullptr || site.patch_id[0] == '\0') {
        return NativeStatus::InvalidSite;
    }

    if (registry.reserve(site.address, site.length, site.patch_id, "VanillaCorePlus") !=
        ClaimResult::Reserved) {
        return NativeStatus::OwnershipConflict;
    }

    std::uint8_t current[kMaxPatchBytes]{};
    if (!memory.read(site.address, current, site.length)) {
        registry.release(site.address, site.patch_id, kOwner);
        return NativeStatus::ReadFailed;
    }
    if (!sameBytes(current, site.expected, site.length)) {
        registry.release(site.address, site.patch_id, kOwner);
        return NativeStatus::ExpectedBytesMismatch;
    }

    if (!memory.write(site.address, site.replacement, site.length)) {
        registry.release(site.address, site.patch_id, kOwner);
        return NativeStatus::WriteFailed;
    }

    std::memcpy(original_, current, site.length);
    std::memcpy(&site_, &site, sizeof(site_));
    memory_ = &memory;
    registry_ = &registry;
    installed_ = true;
    return NativeStatus::Ok;
}

NativeStatus NativeBinding::uninstall(NativeMemory& memory) noexcept {
    if (!installed_ || memory_ != &memory) {
        return NativeStatus::NotInstalled;
    }

    std::uint8_t current[kMaxPatchBytes]{};
    if (!memory.read(site_.address, current, site_.length)) {
        return NativeStatus::ReadFailed;
    }
    // Never undo somebody else's change, even if it looks like a revert.
    if (!sameBytes(current, site_.replacement, site_.length)) {
        return NativeStatus::ForeignModification;
    }
    if (!memory.write(site_.address, original_, site_.length)) {
        return NativeStatus::WriteFailed;
    }

    installed_ = false;
    memory_ = nullptr;
    if (registry_ != nullptr) {
        registry_->release(site_.address, site_.patch_id, kOwner);
        registry_ = nullptr;
    }
    return NativeStatus::Ok;
}

} // namespace vcp

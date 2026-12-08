#pragma once

#include <cstddef>
#include <cstdint>

#include "vcp/executable_identity.hpp"
#include "vcp/module_adapters.hpp"
#include "vcp/patch_registry.hpp"

namespace vcp {

// NATIVE-001 — admission and rollback contract for one native site.
//
// This is infrastructure, not a patch. It contains no address, no signature and
// no expected bytes: the caller supplies a site that must come from an
// accredited profile. It reuses the existing fingerprint check, the existing
// patch ownership registry and the existing accreditation gate.
//
// Consumers are named only as candidates in docs/NATIVE-001-NATIVE-BINDING.md;
// none is bound here because no 1.0 US fingerprint has been verified.

inline constexpr std::size_t kMaxPatchBytes = 32;

struct NativeSite {
    std::uintptr_t address{0};
    std::size_t length{0};
    // Bytes that must already be present, and bytes to write.
    const std::uint8_t* expected{nullptr};
    const std::uint8_t* replacement{nullptr};
    const char* patch_id{nullptr};
};

enum class NativeStatus : std::uint8_t {
    Ok = 0,
    // Not admitted, or admitted but no install attempted.
    NotAdmitted,
    NotInstalled,
    InvalidSite,
    // Another module already owns these bytes.
    OwnershipConflict,
    // The site does not contain the expected bytes: another mod or the wrong
    // build is present, so nothing is written.
    ExpectedBytesMismatch,
    WriteFailed,
    ReadFailed,
    // Bytes changed after install; rollback refuses to clobber them.
    ForeignModification,
    Quarantined,
};

// Minimal abstract view of process memory. The tests use a synthetic buffer; a
// future adapter would wrap ReadProcessMemory/WriteProcessMemory plus page
// protection. No implementation is provided here.
class NativeMemory {
public:
    virtual ~NativeMemory() = default;
    virtual bool read(std::uintptr_t address, std::uint8_t* out,
                      std::size_t length) noexcept = 0;
    virtual bool write(std::uintptr_t address, const std::uint8_t* data,
                       std::size_t length) noexcept = 0;
};

class NativeBinding {
public:
    NativeBinding() = default;
    NativeBinding(const NativeBinding&) = delete;
    NativeBinding& operator=(const NativeBinding&) = delete;
    NativeBinding(NativeBinding&&) = delete;
    NativeBinding& operator=(NativeBinding&&) = delete;

    // Calls and provider lifetime are managed by one host thread. The registry
    // must outlive the binding and every terminal claim.
    // Admission needs an accredited profile with a nonzero id and a complete
    // x86 fingerprint that matches the expected build exactly.
    NativeStatus admit(const SupportedBuild& expected,
                       const ExecutableFingerprint& observed,
                       SignatureAccreditation accreditation) noexcept;
    bool admitted() const noexcept { return admitted_; }

    // Validates the site, reserves ownership, verifies expected bytes, writes
    // and verifies the replacement. An uncertain write retains the claim.
    // The host must keep the target and profile associated and exclude readers
    // and other writers during install and restoration. Registry ownership
    // coordinates only clients using the same registry.
    NativeStatus install(NativeMemory& memory, PatchRegistry& registry,
                         const NativeSite& site) noexcept;

    // Restores the captured original bytes only if the site still holds exactly
    // what this binding wrote.
    NativeStatus uninstall(NativeMemory& memory) noexcept;

    bool installed() const noexcept { return installed_; }
    bool quarantined() const noexcept { return quarantined_; }
    const char* patchId() const noexcept { return patch_id_[0] == 0 ? nullptr : patch_id_; }
    std::uintptr_t address() const noexcept { return address_; }
    std::size_t length() const noexcept { return length_; }

private:
    NativeStatus releaseClaim(NativeStatus status) noexcept;
    std::uintptr_t address_{0};
    std::size_t length_{0};
    char patch_id_[64]{};
    std::uint8_t replacement_[kMaxPatchBytes]{};
    std::uint8_t original_[kMaxPatchBytes]{};
    NativeMemory* memory_{nullptr};
    PatchRegistry* registry_{nullptr};
    bool admitted_{false};
    bool installed_{false};
    bool busy_{false};
    bool quarantined_{false};
};

} // namespace vcp

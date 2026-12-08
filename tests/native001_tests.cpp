// NATIVE-001 — admission, byte verification, ownership and rollback tests.
//
// Synthetic memory and profile only: no process, no address from the game, no
// hook. Checks stay active under NDEBUG.

#include "vcp/native_binding.hpp"

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>

namespace {

int g_checks = 0;
int g_failures = 0;
int g_suite_failures = 0;

#define VCP_CK(expression)                                                     \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(expression)) {                                                   \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": "      \
                      << #expression << '\n';                                  \
            ++g_failures;                                                      \
            ++g_suite_failures;                                                \
        }                                                                      \
    } while (false)

bool harnessCountsFalseCondition() {
    int local_failures = 0;
#define LOCAL_CK(expression)                                                   \
    do {                                                                       \
        if (!(expression)) {                                                   \
            ++local_failures;                                                  \
        }                                                                      \
    } while (false)
    LOCAL_CK(false);
#undef LOCAL_CK
    return local_failures == 1;
}

constexpr std::uintptr_t kBase = 0x1000;

struct SyntheticMemory final : vcp::NativeMemory {
    std::uint8_t bytes[64]{};
    bool fail_read{false};
    bool fail_write{false};
    bool partial_write{false};
    std::uint8_t* change_expected_on_read{nullptr};

    bool inRange(std::uintptr_t address, std::size_t length) const {
        return address >= kBase && address + length <= kBase + sizeof(bytes);
    }

    bool read(std::uintptr_t address, std::uint8_t* out,
              std::size_t length) noexcept override {
        if (fail_read || out == nullptr || !inRange(address, length)) {
            return false;
        }
        std::memcpy(out, bytes + (address - kBase), length);
        if (change_expected_on_read != nullptr) *change_expected_on_read = bytes[address - kBase];
        return true;
    }

    bool write(std::uintptr_t address, const std::uint8_t* data,
               std::size_t length) noexcept override {
        if (fail_write || data == nullptr || !inRange(address, length)) {
            return false;
        }
        if (partial_write) {
            bytes[address - kBase] = data[0];
            return false;
        }
        std::memcpy(bytes + (address - kBase), data, length);
        return true;
    }
};

vcp::SupportedBuild syntheticBuild() {
    vcp::SupportedBuild build{};
    build.name = "synthetic-1.0-us";
    build.fingerprint.machine = vcp::kPeMachineI386;
    build.fingerprint.pe_timestamp = 0x11223344;
    build.fingerprint.image_size = 0x00A00000;
    build.fingerprint.checksum = 0x00000000;
    build.fingerprint.sha256[0] = 0x42;
    return build;
}

constexpr std::uint8_t kExpected[2] = {0x90, 0x90};
constexpr std::uint8_t kReplacement[2] = {0xEB, 0x00};
constexpr vcp::SignatureAccreditation kAccredited{true, 3};

vcp::NativeSite site(std::uintptr_t address, const char* id,
                     const std::uint8_t* expected, const std::uint8_t* replacement,
                     std::size_t length) {
    return vcp::NativeSite{address, length, expected, replacement, id};
}

void suiteN01Admission() {
    const auto build = syntheticBuild();
    vcp::NativeBinding binding;
    SyntheticMemory memory;
    vcp::PatchRegistry registry;

    // No accreditation or no profile id: never admitted.
    VCP_CK(binding.admit(build, build.fingerprint, vcp::SignatureAccreditation{}) ==
           vcp::NativeStatus::NotAdmitted);
    VCP_CK(!binding.admitted());
    VCP_CK(binding.admit(build, build.fingerprint, vcp::SignatureAccreditation{true, 0}) ==
           vcp::NativeStatus::NotAdmitted);

    // A different executable is not admitted even with a valid accreditation.
    auto other = build.fingerprint;
    other.checksum = 0xDEADBEEF;
    VCP_CK(binding.admit(build, other, kAccredited) == vcp::NativeStatus::NotAdmitted);
    VCP_CK(!binding.admitted());
    VCP_CK(binding.install(memory, registry,
                           site(kBase, "vcp.test", kExpected, kReplacement, 2)) ==
           vcp::NativeStatus::NotAdmitted);

    auto incomplete = build;
    incomplete.fingerprint.sha256.fill(0);
    VCP_CK(binding.admit(incomplete, incomplete.fingerprint, kAccredited) == vcp::NativeStatus::NotAdmitted);
    incomplete = build;
    incomplete.fingerprint.image_size = 0;
    VCP_CK(binding.admit(incomplete, incomplete.fingerprint, kAccredited) == vcp::NativeStatus::NotAdmitted);
    incomplete = build;
    incomplete.fingerprint.machine = 0x8664;
    VCP_CK(binding.admit(incomplete, incomplete.fingerprint, kAccredited) == vcp::NativeStatus::NotAdmitted);

    VCP_CK(binding.admit(build, build.fingerprint, kAccredited) == vcp::NativeStatus::Ok);
    VCP_CK(binding.admitted());
}

void suiteN10ExpectedBytesSnapshot() {
    const auto build = syntheticBuild();
    SyntheticMemory memory;
    memory.bytes[0] = 0xCC;
    memory.bytes[1] = kExpected[1];
    std::uint8_t expected[] = {kExpected[0], kExpected[1]};
    memory.change_expected_on_read = expected;
    vcp::PatchRegistry registry;
    vcp::NativeBinding binding;
    VCP_CK(binding.admit(build, build.fingerprint, kAccredited) == vcp::NativeStatus::Ok);
    VCP_CK(binding.install(memory, registry, site(kBase, "vcp.snapshot", expected, kReplacement, 2)) ==
           vcp::NativeStatus::ExpectedBytesMismatch);
    VCP_CK(expected[0] == 0xCC);
    VCP_CK(memory.bytes[0] == 0xCC);
    VCP_CK(registry.size() == 0);
}

void suiteN02InstallAndRollback() {
    const auto build = syntheticBuild();
    SyntheticMemory memory;
    memory.bytes[0] = 0x90;
    memory.bytes[1] = 0x90;
    vcp::PatchRegistry registry;
    vcp::NativeBinding binding;
    VCP_CK(binding.admit(build, build.fingerprint, kAccredited) == vcp::NativeStatus::Ok);

    const auto target = site(kBase, "vcp.fps001", kExpected, kReplacement, 2);
    VCP_CK(binding.install(memory, registry, target) == vcp::NativeStatus::Ok);
    VCP_CK(binding.installed());
    VCP_CK(memory.bytes[0] == 0xEB);
    VCP_CK(memory.bytes[1] == 0x00);
    VCP_CK(registry.size() == 1);
    VCP_CK(std::strcmp(binding.patchId(), "vcp.fps001") == 0);

    VCP_CK(binding.uninstall(memory) == vcp::NativeStatus::Ok);
    VCP_CK(!binding.installed());
    VCP_CK(memory.bytes[0] == 0x90);
    VCP_CK(memory.bytes[1] == 0x90);
    VCP_CK(registry.size() == 0); // ownership released on rollback
    VCP_CK(binding.uninstall(memory) == vcp::NativeStatus::NotInstalled);

    // Released ownership allows a clean second install.
    VCP_CK(binding.install(memory, registry, target) == vcp::NativeStatus::Ok);
    VCP_CK(binding.uninstall(memory) == vcp::NativeStatus::Ok);
    VCP_CK(registry.size() == 0);
}

void suiteN03VerificationFailures() {
    const auto build = syntheticBuild();
    SyntheticMemory memory;
    memory.bytes[0] = 0x90;
    memory.bytes[1] = 0x91; // differs from the expected bytes
    vcp::PatchRegistry registry;
    vcp::NativeBinding binding;
    VCP_CK(binding.admit(build, build.fingerprint, kAccredited) == vcp::NativeStatus::Ok);

    VCP_CK(binding.install(memory, registry,
                           site(kBase, "vcp.fps001", kExpected, kReplacement, 2)) ==
           vcp::NativeStatus::ExpectedBytesMismatch);
    VCP_CK(!binding.installed());
    VCP_CK(memory.bytes[0] == 0x90);
    VCP_CK(memory.bytes[1] == 0x91); // untouched

    // A failed attempt gives its claim back, so retrying is possible.
    VCP_CK(registry.size() == 0);
    memory.fail_read = true;
    VCP_CK(binding.install(memory, registry,
                           site(kBase, "vcp.fps001", kExpected, kReplacement, 2)) ==
           vcp::NativeStatus::ReadFailed);
    VCP_CK(registry.size() == 0);
}

void suiteN04OwnershipConflict() {
    const auto build = syntheticBuild();
    SyntheticMemory memory;
    memory.bytes[0] = 0x90;
    memory.bytes[1] = 0x90;
    vcp::PatchRegistry registry;

    vcp::NativeBinding first;
    vcp::NativeBinding second;
    VCP_CK(first.admit(build, build.fingerprint, kAccredited) == vcp::NativeStatus::Ok);
    VCP_CK(second.admit(build, build.fingerprint, kAccredited) == vcp::NativeStatus::Ok);

    VCP_CK(first.install(memory, registry,
                         site(kBase, "vcp.first", kExpected, kReplacement, 2)) ==
           vcp::NativeStatus::Ok);
    // Another module cannot take the same bytes, even before expected-byte checks.
    VCP_CK(second.install(memory, registry,
                          site(kBase, "vcp.second", kExpected, kReplacement, 2)) ==
           vcp::NativeStatus::OwnershipConflict);
    VCP_CK(!second.installed());

    // Overlapping ranges conflict too.
    const std::uint8_t one = 0xCC;
    VCP_CK(second.install(memory, registry,
                          site(kBase + 1, "vcp.second", &one, &one, 1)) ==
           vcp::NativeStatus::OwnershipConflict);
}

void suiteN05ForeignModification() {
    const auto build = syntheticBuild();
    SyntheticMemory memory;
    memory.bytes[0] = 0x90;
    memory.bytes[1] = 0x90;
    vcp::PatchRegistry registry;
    vcp::NativeBinding binding;
    VCP_CK(binding.admit(build, build.fingerprint, kAccredited) == vcp::NativeStatus::Ok);
    VCP_CK(binding.install(memory, registry,
                           site(kBase, "vcp.fix001", kExpected, kReplacement, 2)) ==
           vcp::NativeStatus::Ok);

    // A third party changes the site after install: rollback must not clobber it.
    memory.bytes[0] = 0xCD;
    VCP_CK(binding.uninstall(memory) == vcp::NativeStatus::ForeignModification);
    VCP_CK(memory.bytes[0] == 0xCD);
    VCP_CK(binding.installed());

    // Restoring our own bytes allows a clean rollback.
    memory.bytes[0] = 0xEB;
    VCP_CK(binding.uninstall(memory) == vcp::NativeStatus::Ok);
    VCP_CK(memory.bytes[0] == 0x90);
    VCP_CK(memory.bytes[1] == 0x90);
}

void suiteN06InvalidSites() {
    const auto build = syntheticBuild();
    SyntheticMemory memory;
    vcp::PatchRegistry registry;
    vcp::NativeBinding binding;
    VCP_CK(binding.admit(build, build.fingerprint, kAccredited) == vcp::NativeStatus::Ok);

    VCP_CK(binding.install(memory, registry,
                           site(0, "vcp.x", kExpected, kReplacement, 2)) ==
           vcp::NativeStatus::InvalidSite);
    VCP_CK(binding.install(memory, registry,
                           site(kBase, "vcp.x", kExpected, kReplacement, 0)) ==
           vcp::NativeStatus::InvalidSite);
    VCP_CK(binding.install(memory, registry,
                           site(kBase, "vcp.x", kExpected, kReplacement,
                                vcp::kMaxPatchBytes + 1)) ==
           vcp::NativeStatus::InvalidSite);
    VCP_CK(binding.install(memory, registry, site(kBase, "vcp.x", nullptr, kReplacement, 2)) ==
           vcp::NativeStatus::InvalidSite);
    VCP_CK(binding.install(memory, registry, site(kBase, "vcp.x", kExpected, nullptr, 2)) ==
           vcp::NativeStatus::InvalidSite);
    VCP_CK(binding.install(memory, registry, site(kBase, "", kExpected, kReplacement, 2)) ==
           vcp::NativeStatus::InvalidSite);
    VCP_CK(binding.install(memory, registry, site(kBase, nullptr, kExpected, kReplacement, 2)) ==
           vcp::NativeStatus::InvalidSite);
    VCP_CK(!binding.installed());
}

void suiteN07WriteFailure() {
    const auto build = syntheticBuild();
    SyntheticMemory memory;
    memory.bytes[0] = 0x90;
    memory.bytes[1] = 0x90;
    memory.fail_write = true;
    vcp::PatchRegistry registry;
    vcp::NativeBinding binding;
    VCP_CK(binding.admit(build, build.fingerprint, kAccredited) == vcp::NativeStatus::Ok);

    VCP_CK(binding.install(memory, registry,
                           site(kBase, "vcp.render002", kExpected, kReplacement, 2)) ==
           vcp::NativeStatus::WriteFailed);
    VCP_CK(!binding.installed());
    VCP_CK(memory.bytes[0] == 0x90);
    VCP_CK(registry.size() == 0);

    // After the failure the same site can be claimed by a healthy attempt.
    memory.fail_write = false;
    VCP_CK(binding.install(memory, registry,
                           site(kBase, "vcp.render002", kExpected, kReplacement, 2)) ==
           vcp::NativeStatus::Ok);
    VCP_CK(binding.uninstall(memory) == vcp::NativeStatus::Ok);
}

void suiteN08FullChainFromConfiguration() {
    // Configuration -> adapter -> native binding on a synthetic site. The
    // profile and the site are fixtures; no game address is involved.
    const auto parsed = vcp::parseConfig(
        "[Core]\nSchemaVersion=1\n[Modules]\nFramePacing=active\n");
    VCP_CK(static_cast<bool>(parsed));

    vcp::ModuleAdapters adapters;
    adapters.configure(parsed.config, kAccredited);
    VCP_CK(adapters.frameRate().state == vcp::AdapterState::Active);

    SyntheticMemory memory;
    memory.bytes[0] = 0x90;
    memory.bytes[1] = 0x90;
    vcp::PatchRegistry registry;
    vcp::NativeBinding binding;
    const auto build = syntheticBuild();
    VCP_CK(binding.admit(build, build.fingerprint, kAccredited) == vcp::NativeStatus::Ok);
    VCP_CK(binding.install(memory, registry,
                           site(kBase, "vcp.fps001", kExpected, kReplacement, 2)) ==
           vcp::NativeStatus::Ok);

    VCP_CK(adapters.frameRateScale(50.0 / 30.0).scale == 1.0);
    VCP_CK(adapters.advanceClock(33.3) == false); // GameTimer is disabled

    VCP_CK(binding.uninstall(memory) == vcp::NativeStatus::Ok);
    VCP_CK(memory.bytes[0] == 0x90);
    VCP_CK(memory.bytes[1] == 0x90);
}

void suiteN09TerminalBinding() {
    const auto build = syntheticBuild();
    {
        SyntheticMemory memory;
        std::memcpy(memory.bytes, kExpected, sizeof(kExpected));
        memory.partial_write = true;
        vcp::PatchRegistry registry;
        vcp::NativeBinding binding;
        VCP_CK(binding.admit(build, build.fingerprint, kAccredited) == vcp::NativeStatus::Ok);
        const auto target = site(kBase, "vcp.partial", kExpected, kReplacement, 2);
        VCP_CK(binding.install(memory, registry, target) == vcp::NativeStatus::Quarantined);
        VCP_CK(binding.quarantined());
        VCP_CK(memory.bytes[0] == kReplacement[0]);
        VCP_CK(memory.bytes[1] == kExpected[1]);
        VCP_CK(binding.admit(build, build.fingerprint, kAccredited) == vcp::NativeStatus::Quarantined);
        VCP_CK(binding.uninstall(memory) == vcp::NativeStatus::Quarantined);
        VCP_CK(registry.size() == 1);
        vcp::NativeBinding competitor;
        VCP_CK(competitor.admit(build, build.fingerprint, kAccredited) == vcp::NativeStatus::Ok);
        VCP_CK(competitor.install(memory, registry, target) == vcp::NativeStatus::OwnershipConflict);
    }
    {
        SyntheticMemory memory;
        std::memcpy(memory.bytes, kExpected, sizeof(kExpected));
        vcp::PatchRegistry registry;
        vcp::NativeBinding binding;
        VCP_CK(binding.admit(build, build.fingerprint, kAccredited) == vcp::NativeStatus::Ok);
        char id[] = "vcp.owned";
        std::uint8_t replacement[] = {kReplacement[0], kReplacement[1]};
        VCP_CK(binding.install(memory, registry, site(kBase, id, kExpected, replacement, 2)) ==
               vcp::NativeStatus::Ok);
        id[0] = 'x';
        replacement[0] = 0;
        VCP_CK(std::strcmp(binding.patchId(), "vcp.owned") == 0);
        VCP_CK(binding.admit(build, build.fingerprint, kAccredited) == vcp::NativeStatus::OwnershipConflict);
        VCP_CK(binding.uninstall(memory) == vcp::NativeStatus::Ok);
        VCP_CK(registry.size() == 0);
        VCP_CK(binding.install(memory, registry, site(kBase, id, kExpected, kReplacement, 2)) ==
               vcp::NativeStatus::Ok);
        memory.partial_write = true;
        VCP_CK(binding.uninstall(memory) == vcp::NativeStatus::Quarantined);
        VCP_CK(binding.quarantined());
        VCP_CK(registry.size() == 1);
    }
}

} // namespace

int main() {
    std::cout << "NATIVE-001 - gated binding and rollback (C++17)\n";
#ifdef NDEBUG
    std::cout << "build: NDEBUG defined (Release-style)\n";
#else
    std::cout << "build: assertions enabled (Debug-style)\n";
#endif
    std::cout << '\n';

    VCP_CK(harnessCountsFalseCondition());

    std::cout << "admission and verification\n";
    suiteN01Admission();
    suiteN03VerificationFailures();
    suiteN10ExpectedBytesSnapshot();
    suiteN06InvalidSites();

    std::cout << "ownership and rollback\n";
    suiteN02InstallAndRollback();
    suiteN04OwnershipConflict();
    suiteN05ForeignModification();
    suiteN07WriteFailure();
    suiteN09TerminalBinding();

    std::cout << "configuration to consumer chain\n";
    suiteN08FullChainFromConfiguration();

    std::cout << '\n';
    if (g_failures != 0) {
        std::cerr << "NATIVE-001: FAILED - " << g_failures << " of " << g_checks
                  << " checks failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "NATIVE-001: ok - " << g_checks << " checks, 0 failed\n";
    return EXIT_SUCCESS;
}

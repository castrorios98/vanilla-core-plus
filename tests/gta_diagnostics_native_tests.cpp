// CORE-050 — accredited passive native source tests.
//
// Portable and deterministic: a synthetic NativeMemory buffer stands in for
// the loaded image, so no game, no process memory and no disk is touched.
// The checks prove the accreditation gate, the read-only sampling contract
// and the sustained-pressure tracker.

#include "vcp/gta_diagnostics_native.hpp"

#include <cstdlib>
#include <cstring>
#include <iostream>

namespace {

int g_checks = 0;
int g_failures = 0;

#define VCP_CK(expression)                                                     \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(expression)) {                                                   \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": "      \
                      << #expression << '\n';                                  \
            ++g_failures;                                                      \
        }                                                                      \
    } while (false)

// MSVC /W4 raises C4127 on the constant conditions below; routing each value
// through this identity keeps the assertion fully active at runtime.
template <typename T>
T runtimeValue(T value) noexcept {
    return value;
}

using vcp::ExecutableFingerprint;
using vcp::GtaNativeSourceProfile;
using vcp::NativeMemory;
using vcp::StreamingPressureTracker;
using vcp::StreamingNativeSample;

constexpr std::uintptr_t kBase = 0x400000;
constexpr std::uintptr_t kCeilingOffset = 0x008A5A80;
constexpr std::uintptr_t kUsedOffset = 0x008E4CB4;

class BufferMemory final : public NativeMemory {
public:
    // The buffer models the full address space starting at zero, so the
    // absolute counter addresses index directly into it.
    bool read(std::uintptr_t address, std::uint8_t* out,
              std::size_t length) noexcept override {
        if (address == 0 || address + length > sizeof(bytes_)) {
            return false;
        }
        std::memcpy(out, bytes_ + address, length);
        return true;
    }
    bool write(std::uintptr_t, const std::uint8_t*, std::size_t) noexcept override {
        // The source must never write; a test that reaches here is a bug.
        wrote_ = true;
        return false;
    }
    void setU32(std::uintptr_t absolute, std::uint32_t value) noexcept {
        std::memcpy(bytes_ + absolute, &value, sizeof(value));
    }
    bool wrote_{false};
    std::uint8_t bytes_[0x00900000]{};
};

ExecutableFingerprint makeFingerprint(std::uint8_t tag) noexcept {
    ExecutableFingerprint fingerprint;
    fingerprint.machine = vcp::kPeMachineI386;
    fingerprint.pe_timestamp = 0x427101CA;
    fingerprint.image_size = 14383616;
    fingerprint.checksum = 0x12345678;
    fingerprint.sha256.fill(tag);
    return fingerprint;
}

GtaNativeSourceProfile makeProfile() noexcept {
    GtaNativeSourceProfile profile;
    profile.build.name = "synthetic 1.0 US";
    profile.build.fingerprint = makeFingerprint(0xAB);
    profile.profile_id = 77;
    return profile;
}

void suiteAccreditation() {
    const auto profile = makeProfile();
    VCP_CK(vcp::accreditNativeSource(makeFingerprint(0xAB), profile) == 77);
    VCP_CK(vcp::accreditNativeSource(makeFingerprint(0xCD), profile) == 0);

    auto unnamed = profile;
    unnamed.profile_id = 0;
    VCP_CK(vcp::accreditNativeSource(makeFingerprint(0xAB), unnamed) == 0);

    auto wrongTimestamp = makeFingerprint(0xAB);
    wrongTimestamp.pe_timestamp = 0x427101CB;
    VCP_CK(vcp::accreditNativeSource(wrongTimestamp, profile) == 0);

    auto wrongSize = makeFingerprint(0xAB);
    wrongSize.image_size = 14383617;
    VCP_CK(vcp::accreditNativeSource(wrongSize, profile) == 0);
}

void suiteSampling() {
    const auto profile = makeProfile();
    // The image buffer is far larger than the default stack: keep it static.
    static BufferMemory memory;
    memory.wrote_ = false;
    memory.setU32(kCeilingOffset, 512u * 1024u * 1024u);
    memory.setU32(kUsedOffset, 256u * 1024u * 1024u);
    // Same values at the relocated window for the base-slide check.
    memory.setU32(kCeilingOffset + 0x10000, 512u * 1024u * 1024u);
    memory.setU32(kUsedOffset + 0x10000, 256u * 1024u * 1024u);

    const auto sample = vcp::sampleStreaming(memory, kBase, profile);
    VCP_CK(sample.valid);
    VCP_CK(sample.ceiling_bytes == 512u * 1024u * 1024u);
    VCP_CK(sample.used_bytes == 256u * 1024u * 1024u);
    VCP_CK(sample.utilization_permille == 500);

    // Relocated base: addresses slide with the module.
    const auto relocated = vcp::sampleStreaming(memory, kBase + 0x10000, profile);
    VCP_CK(relocated.valid);

    VCP_CK(!vcp::sampleStreaming(memory, 0, profile).valid);
    VCP_CK(!vcp::sampleStreaming(memory, kBase - 0x1000, profile).valid);

    auto unaccredited = profile;
    unaccredited.profile_id = 0;
    VCP_CK(!vcp::sampleStreaming(memory, kBase, unaccredited).valid);

    memory.setU32(kUsedOffset, 513u * 1024u * 1024u);
    VCP_CK(!vcp::sampleStreaming(memory, kBase, profile).valid);
    // used = 0 is a plausible empty state, not an invalid sample.
    memory.setU32(kUsedOffset, 0);
    const auto empty = vcp::sampleStreaming(memory, kBase, profile);
    VCP_CK(empty.valid);
    VCP_CK(empty.utilization_permille == 0);
}

void suiteReadOnly() {
    static BufferMemory memory;
    const auto profile = makeProfile();
    (void)vcp::sampleStreaming(memory, kBase, profile);
    VCP_CK(runtimeValue(!memory.wrote_));
}

void suiteTracker() {
    StreamingPressureTracker tracker;
    tracker.configure(3, 900, 1000000);

    VCP_CK(!tracker.observe(true, 899, 1000));
    VCP_CK(!tracker.observe(true, 900, 2000));
    VCP_CK(!tracker.observe(false, 990, 3000));   // invalid breaks the run
    VCP_CK(!tracker.observe(true, 950, 4000));
    VCP_CK(!tracker.observe(true, 950, 5000));
    VCP_CK(tracker.observe(true, 950, 6000));     // third consecutive: report
    VCP_CK(!tracker.observe(true, 950, 7000));    // inside cooldown
    VCP_CK(tracker.observe(true, 990, 1101000));  // cooldown elapsed
    VCP_CK(!tracker.observe(true, 100, 1102000)); // recovery clears the run
    VCP_CK(!tracker.observe(true, 990, 1103000));
    VCP_CK(!tracker.observe(true, 990, 1104000));
    VCP_CK(tracker.observe(true, 990, 1105000));

    tracker.reset();
    VCP_CK(!tracker.observe(true, 990, 2000000));
    VCP_CK(!tracker.observe(true, 990, 2100000));
    VCP_CK(tracker.observe(true, 990, 2200000));
}

} // namespace

int main() {
    suiteAccreditation();
    suiteSampling();
    suiteReadOnly();
    suiteTracker();

    std::cout << "CORE-050 native source: ok - " << g_checks << " checks, "
              << g_failures << " failed\n";
    return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

#pragma once

#include <cstdint>

#include "vcp/executable_identity.hpp"
#include "vcp/native_binding.hpp"

namespace vcp {

// CORE-050 — passive native source for the accredited GTA SA 1.0 US build.
//
// The only values this module reads are the two streaming-budget counters
// verified in docs/FREEBUFF-CORE-048.md section 3 (SAEncyclopedia C2, read
// only):
//
//   0x008A5A80  streaming ceiling (bytes the budget may use)
//   0x008E4CB4  streaming used   (bytes currently in use)
//
// Both are absolute for the default image base 0x400000 and are valid only for
// the exact build whose fingerprint is registered in the profile. The reader
// is injected, so the tests exercise the same code against a synthetic buffer;
// nothing here writes memory, installs a hook, starts a thread or opens a
// file. Without an exact fingerprint match the source is unusable by design.

struct GtaNativeSourceProfile {
    SupportedBuild build{};
    // Non-zero only when the profile carries an accreditation identity.
    std::uint32_t profile_id{0};
    std::uintptr_t default_image_base{0x400000};
    std::uintptr_t streaming_ceiling{0x008A5A80};
    std::uintptr_t streaming_used{0x008E4CB4};
};

struct StreamingNativeSample {
    bool valid{false};
    std::uint32_t used_bytes{0};
    std::uint32_t ceiling_bytes{0};
    // used * 1000 / ceiling; 0 when invalid.
    std::uint32_t utilization_permille{0};
};

// Returns profile_id when the observed fingerprint matches the accredited
// profile byte for byte; otherwise 0. Reuses matchesFingerprint.
std::uint32_t accreditNativeSource(
    const ExecutableFingerprint& observed,
    const GtaNativeSourceProfile& profile) noexcept;

// One read-only sample. Any failed or implausible read (used > ceiling,
// ceiling 0) marks the sample invalid and returns zeros. No allocation.
StreamingNativeSample sampleStreaming(NativeMemory& memory,
                                      std::uintptr_t image_base,
                                      const GtaNativeSourceProfile& profile) noexcept;

// CORE-050 — sustained-pressure detection over the passive samples. Purely
// portable and deterministic: it sees only what sampleStreaming produced.
//
// An anomaly is reported once when `required_samples` consecutive valid
// samples stay at or above `threshold_permille`, and not again before
// `cooldown_us` has passed. Invalid samples (failed or implausible reads)
// break the run instead of extending it.
class StreamingPressureTracker {
public:
    void configure(std::uint32_t required_samples,
                   std::uint32_t threshold_permille,
                   std::uint64_t cooldown_us) noexcept;

    // Returns true exactly when a report is due at `now_us`.
    bool observe(bool valid, std::uint32_t utilization_permille,
                 std::uint64_t now_us) noexcept;

    void reset() noexcept;

private:
    std::uint32_t required_{4};
    std::uint32_t threshold_{900};
    std::uint64_t cooldown_us_{300000000};
    std::uint32_t run_{0};
    std::uint64_t last_report_us_{0};
    bool reported_{false};
};

#if defined(_WIN32)
// Reads the loaded image of the current process through VirtualQuery; fails
// closed when a page is not readable. No write access is ever requested.
class SelfImageReader final : public NativeMemory {
public:
    bool read(std::uintptr_t address, std::uint8_t* out,
              std::size_t length) noexcept override;
    bool write(std::uintptr_t, const std::uint8_t*,
               std::size_t) noexcept override;
};
#endif

} // namespace vcp

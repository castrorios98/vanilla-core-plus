#include "vcp/gta_diagnostics_native.hpp"

#include <cstring>

#if defined(_WIN32)
#include <Windows.h>
#endif

namespace vcp {

std::uint32_t accreditNativeSource(
    const ExecutableFingerprint& observed,
    const GtaNativeSourceProfile& profile) noexcept {
    if (profile.profile_id == 0) {
        return 0;
    }
    if (!matchesFingerprint(observed, profile.build)) {
        return 0;
    }
    return profile.profile_id;
}

StreamingNativeSample sampleStreaming(NativeMemory& memory,
                                      std::uintptr_t image_base,
                                      const GtaNativeSourceProfile& profile) noexcept {
    StreamingNativeSample result;
    if (profile.profile_id == 0 || image_base == 0 ||
        image_base < profile.default_image_base) {
        return result;
    }

    const auto slide = image_base - profile.default_image_base;
    const auto ceiling_address = profile.streaming_ceiling + slide;
    const auto used_address = profile.streaming_used + slide;

    std::uint32_t ceiling = 0;
    std::uint32_t used = 0;
    if (!memory.read(ceiling_address, reinterpret_cast<std::uint8_t*>(&ceiling),
                     sizeof(ceiling)) ||
        !memory.read(used_address, reinterpret_cast<std::uint8_t*>(&used),
                     sizeof(used))) {
        return result;
    }
    // Implausible state: no budget or used beyond the ceiling means the source
    // semantics do not hold for this process, so nothing is reported.
    if (ceiling == 0 || used > ceiling) {
        return result;
    }

    result.valid = true;
    result.used_bytes = used;
    result.ceiling_bytes = ceiling;
    result.utilization_permille =
        static_cast<std::uint32_t>((static_cast<std::uint64_t>(used) * 1000ull) /
                                   ceiling);
    return result;
}

#if defined(_WIN32)

bool SelfImageReader::read(std::uintptr_t address, std::uint8_t* out,                           std::size_t length) noexcept {
    if (out == nullptr || length == 0 ||
        address > UINTPTR_MAX - length) {
        return false;
    }
    MEMORY_BASIC_INFORMATION info{};
    if (VirtualQuery(reinterpret_cast<LPCVOID>(address), &info,
                     sizeof(info)) != sizeof(info)) {
        return false;
    }
    if (info.State != MEM_COMMIT ||
        (info.Protect & PAGE_GUARD) != 0 ||
        (info.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY |
                         PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE |
                         PAGE_EXECUTE_WRITECOPY)) == 0) {
        return false;
    }
    // Fail closed instead of racing a decommit between the query and the read.
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), length);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return true;
}

bool SelfImageReader::write(std::uintptr_t, const std::uint8_t*,
                            std::size_t) noexcept {
    // CORE-050 is read-only by contract: the diagnostic source never writes.
    return false;
}

#endif // _WIN32

void StreamingPressureTracker::configure(std::uint32_t required_samples,
                                         std::uint32_t threshold_permille,
                                         std::uint64_t cooldown_us) noexcept {
    if (required_samples >= 1 && required_samples <= 240 &&
        threshold_permille >= 1 && threshold_permille <= 1000 &&
        cooldown_us >= 1000000) {
        required_ = required_samples;
        threshold_ = threshold_permille;
        cooldown_us_ = cooldown_us;
    }
}

bool StreamingPressureTracker::observe(bool valid,
                                       std::uint32_t utilization_permille,
                                       std::uint64_t now_us) noexcept {
    if (!valid || utilization_permille < threshold_) {
        run_ = 0;
        reported_ = false;
        return false;
    }
    ++run_;
    if (run_ < required_) {
        return false;
    }
    if (reported_) {
        if (now_us - last_report_us_ < cooldown_us_) {
            return false;
        }
        last_report_us_ = now_us;
        return true;
    }
    reported_ = true;
    last_report_us_ = now_us;
    return true;
}

void StreamingPressureTracker::reset() noexcept {
    run_ = 0;
    reported_ = false;
    last_report_us_ = 0;
}

} // namespace vcp

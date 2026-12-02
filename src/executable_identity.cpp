#include "vcp/executable_identity.hpp"

namespace vcp {

bool matchesFingerprint(const ExecutableFingerprint& observed,
                        const SupportedBuild& supported) noexcept {
    return observed.machine == supported.fingerprint.machine &&
           observed.pe_timestamp == supported.fingerprint.pe_timestamp &&
           observed.image_size == supported.fingerprint.image_size &&
           observed.checksum == supported.fingerprint.checksum &&
           observed.sha256 == supported.fingerprint.sha256;
}

const SupportedBuild* findSupportedBuild(const ExecutableFingerprint& observed,
                                         const SupportedBuild* supported,
                                         std::size_t supported_count) noexcept {
    if (supported == nullptr) {
        return nullptr;
    }
    for (std::size_t index = 0; index < supported_count; ++index) {
        if (matchesFingerprint(observed, supported[index])) {
            return &supported[index];
        }
    }
    return nullptr;
}

} // namespace vcp

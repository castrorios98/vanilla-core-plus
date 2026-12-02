#pragma once

#include "vcp/host_executable.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace vcp::detail {

inline HostInspection hostReadFailure(HostReadError error) noexcept {
    HostInspection result;
    result.error = error;
    return result;
}

template <typename Reader>
HostInspection readExecutable(Reader& reader) noexcept {
    constexpr std::uint64_t maxBytes = 32U * 1024U * 1024U;
    constexpr std::uint32_t chunkBytes = 64U * 1024U;
    std::uint64_t fileSize = 0;
    if (!reader.size(fileSize) || fileSize == 0 || fileSize > maxBytes) {
        return hostReadFailure(HostReadError::InvalidFileSize);
    }

    const auto imageSize = static_cast<std::size_t>(fileSize);
    auto bytes = reader.allocate(imageSize);
    if (!bytes) {
        return hostReadFailure(HostReadError::AllocationFailed);
    }

    std::size_t offset = 0;
    while (offset < imageSize) {
        const auto remaining = imageSize - offset;
        const auto requested = static_cast<std::uint32_t>(
            remaining > chunkBytes ? chunkBytes : remaining);
        std::uint32_t received = 0;
        if (!reader.read(bytes.get() + offset, requested, received) ||
            received == 0 || received > requested) {
            return hostReadFailure(HostReadError::FileReadFailed);
        }
        offset += received;
    }

    char extra{};
    std::uint32_t received = 0;
    std::uint64_t finalSize = 0;
    if (!reader.read(&extra, 1, received) || received != 0 ||
        !reader.size(finalSize) || finalSize != fileSize) {
        return hostReadFailure(HostReadError::FileReadFailed);
    }

    HostInspection result;
    result.pe = inspectPe32(std::string_view(bytes.get(), imageSize));
    result.error = result.pe ? HostReadError::None : HostReadError::InvalidPeImage;
    return result;
}

} // namespace vcp::detail

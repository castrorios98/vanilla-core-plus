#include "vcp/pe_image.hpp"

#include "vcp/sha256.hpp"

#include <cstddef>
#include <cstdint>

namespace vcp {
namespace {

constexpr std::size_t kDosHeaderSize = 64;
constexpr std::size_t kNtHeaderSize = 24;
constexpr std::size_t kOptionalHeader32Size = 96;
constexpr std::size_t kSectionHeaderSize = 40;
constexpr std::uint16_t kPe32Magic = 0x010b;
constexpr std::uint16_t kMaximumSectionCount = 96;

bool rangeAvailable(std::size_t image_size, std::size_t offset,
                    std::size_t length) noexcept {
    return offset <= image_size && length <= image_size - offset;
}

std::uint16_t readU16(std::string_view image, std::size_t offset) noexcept {
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(image.data() + offset);
    return static_cast<std::uint16_t>(bytes[0]) |
           (static_cast<std::uint16_t>(bytes[1]) << 8U);
}

std::uint32_t readU32(std::string_view image, std::size_t offset) noexcept {
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(image.data() + offset);
    return static_cast<std::uint32_t>(bytes[0]) |
           (static_cast<std::uint32_t>(bytes[1]) << 8U) |
           (static_cast<std::uint32_t>(bytes[2]) << 16U) |
           (static_cast<std::uint32_t>(bytes[3]) << 24U);
}

bool bytesEqual(std::string_view image, std::size_t offset,
                const char* expected, std::size_t length) noexcept {
    for (std::size_t index = 0; index < length; ++index) {
        if (image[offset + index] != expected[index]) {
            return false;
        }
    }
    return true;
}

PeInspection failure(PeImageError error) noexcept {
    PeInspection result;
    result.error = error;
    return result;
}

} // namespace

PeInspection inspectPe32(std::string_view image) noexcept {
    if (!rangeAvailable(image.size(), 0, kDosHeaderSize)) {
        return failure(PeImageError::TruncatedDosHeader);
    }
    if (!bytesEqual(image, 0, "MZ", 2)) {
        return failure(PeImageError::InvalidDosSignature);
    }

    const auto nt_offset = static_cast<std::size_t>(readU32(image, 0x3c));
    if (nt_offset < kDosHeaderSize) {
        return failure(PeImageError::InvalidNtOffset);
    }
    if (!rangeAvailable(image.size(), nt_offset, kNtHeaderSize)) {
        return failure(PeImageError::TruncatedNtHeaders);
    }
    if (!bytesEqual(image, nt_offset, "PE\0\0", 4)) {
        return failure(PeImageError::InvalidPeSignature);
    }

    const auto file_header = nt_offset + 4;
    const auto machine = readU16(image, file_header);
    const auto section_count = readU16(image, file_header + 2);
    const auto timestamp = readU32(image, file_header + 4);
    const auto optional_size = readU16(image, file_header + 16);
    if (machine != kPeMachineI386) {
        return failure(PeImageError::UnsupportedMachine);
    }
    if (section_count == 0 || section_count > kMaximumSectionCount) {
        return failure(PeImageError::InvalidSectionCount);
    }

    const auto optional_offset = nt_offset + kNtHeaderSize;
    if (optional_size < kOptionalHeader32Size ||
        !rangeAvailable(image.size(), optional_offset, optional_size)) {
        return failure(PeImageError::TruncatedOptionalHeader);
    }
    if (readU16(image, optional_offset) != kPe32Magic) {
        return failure(PeImageError::UnsupportedOptionalHeader);
    }

    const auto image_size = readU32(image, optional_offset + 56);
    const auto headers_size = readU32(image, optional_offset + 60);
    const auto checksum = readU32(image, optional_offset + 64);
    if (image_size == 0 || image_size < headers_size) {
        return failure(PeImageError::InvalidImageSize);
    }
    if (headers_size == 0 || headers_size > image.size()) {
        return failure(PeImageError::InvalidHeadersSize);
    }

    const auto section_table_offset = optional_offset + optional_size;
    const auto section_table_size =
        static_cast<std::size_t>(section_count) * kSectionHeaderSize;
    if (!rangeAvailable(image.size(), section_table_offset, section_table_size)) {
        return failure(PeImageError::TruncatedSectionTable);
    }
    if (section_table_offset + section_table_size > headers_size) {
        return failure(PeImageError::InvalidHeadersSize);
    }

    PeInspection result;
    result.error = PeImageError::None;
    result.fingerprint.machine = machine;
    result.fingerprint.pe_timestamp = timestamp;
    result.fingerprint.image_size = image_size;
    result.fingerprint.checksum = checksum;
    if (!sha256(image, result.fingerprint.sha256)) {
        return failure(PeImageError::HashFailure);
    }
    return result;
}

} // namespace vcp

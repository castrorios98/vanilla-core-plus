#include "vcp/pe_image.hpp"
#include "vcp/sha256.hpp"
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>

namespace {

int failures = 0;
const char kHexDigits[] = "0123456789abcdef";

#define CHECK(expression) do { \
    if (!(expression)) { \
        std::cerr << __FILE__ << ':' << __LINE__ << ": " #expression " failed\n"; \
        ++failures; \
    } \
} while (false)

void writeU16(std::string& image, std::size_t offset, std::uint16_t value) {
    image[offset] = static_cast<char>(value);
    image[offset + 1] = static_cast<char>(value >> 8U);
}

void writeU32(std::string& image, std::size_t offset, std::uint32_t value) {
    for (std::size_t index = 0; index < 4; ++index) {
        image[offset + index] = static_cast<char>(value >> (index * 8U));
    }
}

std::string digestHex(const vcp::Sha256Digest& digest) {
    std::string result;
    result.reserve(digest.size() * 2);
    for (const auto byte : digest) {
        result.push_back(kHexDigits[byte >> 4U]);
        result.push_back(kHexDigits[byte & 0x0fU]);
    }
    return result;
}

std::string makeMinimalPe32() {
    std::string image(0x200, '\0');
    image[0] = 'M';
    image[1] = 'Z';
    writeU32(image, 0x3c, 0x80);
    image[0x80] = 'P';
    image[0x81] = 'E';
    writeU16(image, 0x84, vcp::kPeMachineI386);
    writeU16(image, 0x86, 1);
    writeU32(image, 0x88, 0x12345678);
    writeU16(image, 0x94, 0xe0);
    writeU16(image, 0x98, 0x010b);
    writeU32(image, 0x98 + 56, 0x1000);
    writeU32(image, 0x98 + 60, 0x200);
    writeU32(image, 0x98 + 64, 0xaabbccdd);
    return image;
}

void testSha256() {
    vcp::Sha256Digest digest{};
    CHECK(vcp::sha256("", digest));
    CHECK(digestHex(digest) ==
          "e3b0c44298fc1c149afbf4c8996fb924"
          "27ae41e4649b934ca495991b7852b855");
    CHECK(vcp::sha256("abc", digest));
    CHECK(digestHex(digest) ==
          "ba7816bf8f01cfea414140de5dae2223"
          "b00361a396177a9cb410ff61f20015ad");
}

void testPeImageInspection() {
    auto image = makeMinimalPe32();
    const auto inspected = vcp::inspectPe32(image);
    CHECK(static_cast<bool>(inspected));
    CHECK(inspected.fingerprint.machine == vcp::kPeMachineI386);
    CHECK(inspected.fingerprint.pe_timestamp == 0x12345678);
    CHECK(inspected.fingerprint.image_size == 0x1000);
    CHECK(inspected.fingerprint.checksum == 0xaabbccdd);
    vcp::Sha256Digest expected_hash{};
    CHECK(vcp::sha256(image, expected_hash));
    CHECK(inspected.fingerprint.sha256 == expected_hash);

    CHECK(vcp::inspectPe32("MZ").error == vcp::PeImageError::TruncatedDosHeader);

    auto invalid_dos = image;
    invalid_dos[0] = 'N';
    CHECK(vcp::inspectPe32(invalid_dos).error ==
          vcp::PeImageError::InvalidDosSignature);

    auto invalid_nt_offset = image;
    writeU32(invalid_nt_offset, 0x3c, 0x20);
    CHECK(vcp::inspectPe32(invalid_nt_offset).error ==
          vcp::PeImageError::InvalidNtOffset);
    writeU32(invalid_nt_offset, 0x3c, 0xffffffffU);
    CHECK(vcp::inspectPe32(invalid_nt_offset).error ==
          vcp::PeImageError::TruncatedNtHeaders);

    auto invalid_pe_signature = image;
    invalid_pe_signature[0x80] = 'N';
    CHECK(vcp::inspectPe32(invalid_pe_signature).error ==
          vcp::PeImageError::InvalidPeSignature);

    auto truncated_nt_headers = image;
    truncated_nt_headers.resize(0x80 + 20);
    CHECK(vcp::inspectPe32(truncated_nt_headers).error ==
          vcp::PeImageError::TruncatedNtHeaders);

    auto oversized_section_count = image;
    writeU16(oversized_section_count, 0x86, 97);
    CHECK(vcp::inspectPe32(oversized_section_count).error ==
          vcp::PeImageError::InvalidSectionCount);

    auto invalid_image_size = image;
    writeU32(invalid_image_size, 0x98 + 56, 0);
    CHECK(vcp::inspectPe32(invalid_image_size).error ==
          vcp::PeImageError::InvalidImageSize);

    auto invalid_headers_size = image;
    writeU32(invalid_headers_size, 0x98 + 60, 0);
    CHECK(vcp::inspectPe32(invalid_headers_size).error ==
          vcp::PeImageError::InvalidHeadersSize);

    auto incomplete_section_headers = image;
    writeU32(incomplete_section_headers, 0x98 + 60, 0x180);
    CHECK(vcp::inspectPe32(incomplete_section_headers).error ==
          vcp::PeImageError::InvalidHeadersSize);

    auto invalid_machine = image;
    writeU16(invalid_machine, 0x84, 0x8664);
    CHECK(vcp::inspectPe32(invalid_machine).error ==
          vcp::PeImageError::UnsupportedMachine);

    auto invalid_section_count = image;
    writeU16(invalid_section_count, 0x86, 0);
    CHECK(vcp::inspectPe32(invalid_section_count).error ==
          vcp::PeImageError::InvalidSectionCount);

    auto invalid_optional_header = image;
    writeU16(invalid_optional_header, 0x94, 95);
    CHECK(vcp::inspectPe32(invalid_optional_header).error ==
          vcp::PeImageError::TruncatedOptionalHeader);

    auto pe32_plus = image;
    writeU16(pe32_plus, 0x98, 0x020b);
    CHECK(vcp::inspectPe32(pe32_plus).error ==
          vcp::PeImageError::UnsupportedOptionalHeader);

    auto truncated_sections = image;
    writeU32(truncated_sections, 0x98 + 60, 0x180);
    truncated_sections.resize(0x190);
    CHECK(vcp::inspectPe32(truncated_sections).error ==
          vcp::PeImageError::TruncatedSectionTable);
}

} // namespace
int main(){
    testSha256();
    testPeImageInspection();
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

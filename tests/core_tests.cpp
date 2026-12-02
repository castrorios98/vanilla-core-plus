#include "vcp/config.hpp"
#include "vcp/executable_identity.hpp"
#include "vcp/frame_time_window.hpp"
#include "vcp/log_buffer.hpp"
#include "vcp/patch_registry.hpp"
#include "vcp/pe_image.hpp"
#include "vcp/sha256.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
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

void testConfigParser() {
    const auto parsed = vcp::parseConfig(
        "; defaults are safe\n"
        "[Modules]\n"
        "Diagnostics = diagnostic\n"
        "Visibility = disabled\n"
        "Streaming = active\n"
        "Limits = disabled\n"
        "FramePacing = disabled\n"
        "[Diagnostics]\n"
        "FrameTimeWindow = 1200\n");
    CHECK(static_cast<bool>(parsed));
    CHECK(parsed.config.mode(vcp::ModuleId::Streaming) == vcp::ModuleMode::Active);
    CHECK(parsed.config.mode(vcp::ModuleId::Visibility) == vcp::ModuleMode::Disabled);
    CHECK(parsed.config.frame_time_window == 1200);

    const auto duplicate = vcp::parseConfig(
        "[Modules]\nVisibility=disabled\nVisibility=active\n");
    CHECK(duplicate.error == vcp::ConfigError::DuplicateKey);
    CHECK(duplicate.line == 3);

    const auto malformed = vcp::parseConfig("[Modules\nVisibility=active\n");
    CHECK(malformed.error == vcp::ConfigError::InvalidEntry);
    CHECK(malformed.line == 1);

    const auto unknown = vcp::parseConfig("[Modules]\nVisibilty=active\n");
    CHECK(unknown.error == vcp::ConfigError::UnknownKey);

    const auto invalidWindow = vcp::parseConfig(
        "[Diagnostics]\nFrameTimeWindow=3601\n");
    CHECK(invalidWindow.error == vcp::ConfigError::InvalidValue);

    const std::string oversized(16 * 1024 + 1, 'x');
    CHECK(vcp::parseConfig(oversized).error == vcp::ConfigError::InputTooLarge);

    const std::string longLine(257, 'x');
    CHECK(vcp::parseConfig(longLine).error == vcp::ConfigError::LineTooLong);
}

void testExecutableIdentity() {
    vcp::SupportedBuild supported{};
    supported.name = "test-only";
    supported.fingerprint.machine = vcp::kPeMachineI386;
    supported.fingerprint.pe_timestamp = 123;
    supported.fingerprint.image_size = 456;
    supported.fingerprint.checksum = 789;
    supported.fingerprint.sha256[0] = 42;

    auto observed = supported.fingerprint;
    CHECK(vcp::matchesFingerprint(observed, supported));

    observed.sha256[0] = 43;
    CHECK(!vcp::matchesFingerprint(observed, supported));
    CHECK(vcp::findSupportedBuild(observed, &supported, 1) == nullptr);
    CHECK(vcp::findSupportedBuild(observed, nullptr, 0) == nullptr);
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

void testPatchRegistry() {
    vcp::PatchRegistry registry;
    CHECK(registry.reserve(0x1000, "visibility.lod", "visibility") ==
          vcp::ClaimResult::Reserved);
    CHECK(registry.reserve(0x1000, "visibility.lod", "visibility") ==
          vcp::ClaimResult::Duplicate);
    CHECK(registry.reserve(0x1000, "streaming.reader", "streaming") ==
          vcp::ClaimResult::Conflict);
    CHECK(registry.reserve(0x2000, "visibility.lod", "visibility") ==
          vcp::ClaimResult::Conflict);
    CHECK(registry.reserve(0, "invalid", "test") == vcp::ClaimResult::Invalid);
    CHECK(registry.size() == 1);

    vcp::PatchRegistry full;
    for (std::size_t index = 0; index < vcp::PatchRegistry::kCapacity; ++index) {
        const auto id = "patch-" + std::to_string(index);
        CHECK(full.reserve(0x1000 + index, id, "test") == vcp::ClaimResult::Reserved);
    }
    CHECK(full.reserve(0x9000, "overflow", "test") == vcp::ClaimResult::Full);
}

void testFrameTimeWindow() {
    vcp::FrameTimeWindow window;
    CHECK(!window.record(0.0));
    CHECK(!window.record(-1.0));
    CHECK(!window.record(std::numeric_limits<double>::infinity()));

    CHECK(window.record(16.0));
    CHECK(window.record(33.334));
    CHECK(window.record(51.0));
    CHECK(window.record(101.0));

    const auto stats = window.snapshot();
    CHECK(stats.sample_count == 4);
    CHECK(std::abs(stats.median_ms - 33.334) < 0.001);
    CHECK(std::abs(stats.p95_ms - 101.0) < 0.001);
    CHECK(std::abs(stats.p99_ms - 101.0) < 0.001);
    CHECK(stats.over_33_333_ms == 3);
    CHECK(stats.over_50_ms == 2);
    CHECK(stats.over_100_ms == 1);

    window.clear();
    CHECK(window.snapshot().sample_count == 0);
}

void testBoundedLog() {
    vcp::BoundedLog log;
    for (std::size_t index = 0; index < vcp::BoundedLog::kCapacity + 2; ++index) {
        log.push(vcp::LogLevel::Info, std::to_string(index));
    }
    const auto snapshot = log.snapshot();
    CHECK(snapshot.count == vcp::BoundedLog::kCapacity);
    CHECK(std::string(snapshot.entries[0].message.data()) == "2");
    CHECK(std::string(snapshot.entries[snapshot.count - 1].message.data()) == "129");

    const std::string longMessage(vcp::BoundedLog::kMessageCapacity + 10, 'x');
    log.push(vcp::LogLevel::Warning, longMessage);
    const auto truncated = log.snapshot();
    CHECK(std::char_traits<char>::length(
              truncated.entries[truncated.count - 1].message.data()) ==
          vcp::BoundedLog::kMessageCapacity - 1);
}

} // namespace

int main() {
    testConfigParser();
    testExecutableIdentity();
    testSha256();
    testPeImageInspection();
    testPatchRegistry();
    testFrameTimeWindow();
    testBoundedLog();
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

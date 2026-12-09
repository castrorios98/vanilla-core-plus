#include "vcp/config.hpp"
#include "vcp/executable_identity.hpp"
#include "vcp/frame_time_window.hpp"
#include "vcp/log_buffer.hpp"
#include "vcp/patch_registry.hpp"

#include <array>
#include <cmath>
#include <atomic>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>
#include <thread>

namespace {

int failures = 0;

#define CHECK(expression) do { \
    if (!(expression)) { \
        std::cerr << __FILE__ << ':' << __LINE__ << ": " #expression " failed\n"; \
        ++failures; \
    } \
} while (false)

void testConfigParser() {
    const auto parsed = vcp::parseConfig(
        "; defaults are safe\n"
        "[Core]\n"
        "SchemaVersion = 1 ; current schema\n"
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

    const std::string bomCrLf =
        std::string("\xEF\xBB\xBF") +
        "[Core] ; version\n"
        "SchemaVersion=1 # current\n"
        "[Modules] ; module section\n"
        "Visibility = disabled ; inline comment\n"
        "[Diagnostics]\r\n"
        "FrameTimeWindow = 30 # lower boundary\r\n";
    const auto parsedBomCrLf = vcp::parseConfig(bomCrLf);
    CHECK(static_cast<bool>(parsedBomCrLf));
    CHECK(parsedBomCrLf.config.frame_time_window == 30);

    // CORE-050: [HostBuild] accreditation section. Complete pair only, digest
    // must be 64 hex characters, unknown keys stay rejected.
    const std::string hostBuildBase =
        "[Core]\nSchemaVersion=1\n[HostBuild]\n";
    const std::string digest64(64, 'a');
    const auto hostBuild = vcp::parseConfig(
        hostBuildBase + "ProfileId = 42\nExpectedSha256 = " + digest64 + "\n");
    CHECK(static_cast<bool>(hostBuild));
    CHECK(hostBuild.config.host_build.configured);
    CHECK(hostBuild.config.host_build.profile_id == 42);
    CHECK(hostBuild.config.host_build.expected_sha256[0] == 0xaa);
    CHECK(hostBuild.config.host_build.expected_sha256[31] == 0xaa);

    const auto hostBuildUppercase = vcp::parseConfig(
        hostBuildBase + "ProfileId = 1\nExpectedSha256 = " +
        std::string(64, 'F') + "\n");
    CHECK(static_cast<bool>(hostBuildUppercase));
    CHECK(hostBuildUppercase.config.host_build.expected_sha256[0] == 0xff);

    const auto hostBuildMissingDigest = vcp::parseConfig(
        hostBuildBase + "ProfileId = 42\n");
    CHECK(hostBuildMissingDigest.error == vcp::ConfigError::InvalidValue);
    const auto hostBuildMissingId = vcp::parseConfig(
        hostBuildBase + "ExpectedSha256 = " + digest64 + "\n");
    CHECK(hostBuildMissingId.error == vcp::ConfigError::InvalidValue);
    const auto hostBuildShortDigest = vcp::parseConfig(
        hostBuildBase + "ProfileId = 42\nExpectedSha256 = abcdef\n");
    CHECK(hostBuildShortDigest.error == vcp::ConfigError::InvalidValue);
    const auto hostBuildBadHex = vcp::parseConfig(
        hostBuildBase + "ProfileId = 42\nExpectedSha256 = " +
        std::string(64, 'g') + "\n");
    CHECK(hostBuildBadHex.error == vcp::ConfigError::InvalidValue);
    const auto hostBuildZeroId = vcp::parseConfig(
        hostBuildBase + "ProfileId = 0\nExpectedSha256 = " + digest64 + "\n");
    CHECK(hostBuildZeroId.error == vcp::ConfigError::InvalidValue);
    const auto hostBuildDuplicate = vcp::parseConfig(
        hostBuildBase + "ProfileId = 42\nProfileId = 43\nExpectedSha256 = " +
        digest64 + "\n");
    CHECK(hostBuildDuplicate.error == vcp::ConfigError::DuplicateKey);
    const auto hostBuildUnknownKey = vcp::parseConfig(
        hostBuildBase + "ProfileId = 42\nExpectedSha256 = " + digest64 +
        "\nDigest = x\n");
    CHECK(hostBuildUnknownKey.error == vcp::ConfigError::UnknownKey);
    // Without the section the accreditation stays unconfigured: fail-closed.
    const auto noHostBuild = vcp::parseConfig(
        "[Core]\nSchemaVersion=1\n");
    CHECK(static_cast<bool>(noHostBuild));
    CHECK(!noHostBuild.config.host_build.configured);
    CHECK(noHostBuild.config.host_build.profile_id == 0);

    const auto exactInputLimit = [] {
        std::string input = "[Core]\nSchemaVersion=1\n";
        while (input.size() < 16 * 1024) {
            const auto remaining = 16 * 1024 - input.size();
            if (remaining > 256) {
                input.push_back(';');
                input.append(254, 'x');
                input.push_back('\n');
            } else {
                input.push_back(';');
                input.append(remaining - 1, 'x');
            }
        }
        return input;
    }();
    CHECK(exactInputLimit.size() == 16 * 1024);
    CHECK(static_cast<bool>(vcp::parseConfig(exactInputLimit)));

    const auto missingVersion = vcp::parseConfig("[Modules]\nVisibility=disabled\n");
    CHECK(missingVersion.error == vcp::ConfigError::MissingSchemaVersion);
    const auto unsupportedVersion = vcp::parseConfig(
        "[Core]\nSchemaVersion=2\n");
    CHECK(unsupportedVersion.error == vcp::ConfigError::UnsupportedSchemaVersion);
    const auto duplicateVersion = vcp::parseConfig(
        "[Core]\nSchemaVersion=1\nSchemaVersion=1\n");
    CHECK(duplicateVersion.error == vcp::ConfigError::DuplicateKey);
    const auto malformedVersion = vcp::parseConfig(
        "[Core]\nSchemaVersion=1#adjacent\n");
    CHECK(malformedVersion.error == vcp::ConfigError::InvalidValue);

    const auto duplicate = vcp::parseConfig(
        "[Core]\nSchemaVersion=1\n[Modules]\n"
        "Visibility=disabled\nVisibility=active\n");
    CHECK(duplicate.error == vcp::ConfigError::DuplicateKey);
    CHECK(duplicate.line == 5);

    const auto malformed = vcp::parseConfig(
        "[Core]\nSchemaVersion=1\n[Modules\nVisibility=active\n");
    CHECK(malformed.error == vcp::ConfigError::InvalidEntry);
    CHECK(malformed.line == 3);

    const auto unknownVersioned = vcp::parseConfig(
        "[Core]\nSchemaVersion=1\n[Modules]\nVisibilty=active\n");
    CHECK(unknownVersioned.error == vcp::ConfigError::UnknownKey);

    const auto invalidWindow = vcp::parseConfig(
        "[Core]\nSchemaVersion=1\n[Diagnostics]\nFrameTimeWindow=3601\n");
    CHECK(invalidWindow.error == vcp::ConfigError::InvalidValue);
    // A rejected config must never return partially enabled modules or settings.
    const std::string stagedPrefix =
        "[Core]\nSchemaVersion=1\n[Modules]\nStreaming=active\n"
        "[Diagnostics]\nFrameTimeWindow=1200\n";
    const vcp::Config defaults{};
    for (const std::string& suffix : {std::string("Unknown=1\n"),
                                    std::string("[Invalid]\n"),
                                    std::string("FrameTimeWindow=9999\n"),
                                    std::string(257, 'x'),
                                    std::string("x\0y", 3)}) {
        const auto rejected = vcp::parseConfig(stagedPrefix + suffix);
        CHECK(!static_cast<bool>(rejected));
        CHECK(rejected.config.modules == defaults.modules);
        CHECK(rejected.config.frame_time_window == defaults.frame_time_window);
    }
    const auto missingAfterActive = vcp::parseConfig("[Modules]\nStreaming=active\n");
    CHECK(missingAfterActive.error == vcp::ConfigError::MissingSchemaVersion);
    CHECK(missingAfterActive.config.modules == defaults.modules);
    const auto minimumWindow = vcp::parseConfig(
        "[Core]\nSchemaVersion=1\n[Diagnostics]\nFrameTimeWindow=30\n");
    CHECK(static_cast<bool>(minimumWindow));

    std::string nulInput = "[Core]\nSchemaVersion=1\n[Modules]\nVis";
    nulInput.push_back('\0');
    nulInput += "ibility=active\n";
    CHECK(vcp::parseConfig(nulInput).error == vcp::ConfigError::EmbeddedNull);

    CHECK(vcp::configErrorMessage(vcp::ConfigError::UnknownKey).size() < 64);
    CHECK(vcp::configErrorMessage(vcp::ConfigError::UnsupportedSchemaVersion).size() < 64);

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

void testPatchRegistry() {
    vcp::PatchRegistry registry;
    CHECK(registry.reserve(0x1000, 16, "visibility.lod", "visibility") ==
          vcp::ClaimResult::Reserved);
    CHECK(registry.reserve(0x1000, 16, "visibility.lod", "visibility") ==
          vcp::ClaimResult::Duplicate);
    CHECK(registry.reserve(0x1000, 16, "streaming.reader", "streaming") ==
          vcp::ClaimResult::Conflict);
    CHECK(registry.reserve(0x2000, 16, "visibility.lod", "visibility") ==
          vcp::ClaimResult::Conflict);
    CHECK(registry.reserve(0x1008, 4, "partial", "test") ==
          vcp::ClaimResult::Conflict);
    CHECK(registry.reserve(0x1004, 2, "contained", "test") ==
          vcp::ClaimResult::Conflict);
    CHECK(registry.reserve(0x0ff0, 32, "contains", "test") ==
          vcp::ClaimResult::Conflict);
    CHECK(registry.reserve(0x1010, 2, "adjacent", "test") ==
          vcp::ClaimResult::Reserved);
    CHECK(registry.reserve(0x3000, 0, "zero-length", "test") ==
          vcp::ClaimResult::Invalid);
    CHECK(registry.reserve(0, 1, "null-address", "test") ==
          vcp::ClaimResult::Invalid);
    const auto maxAddress = std::numeric_limits<std::uintptr_t>::max();
    CHECK(registry.reserve(maxAddress, 1, "overflow", "test") ==
          vcp::ClaimResult::Invalid);
    CHECK(registry.reserve(maxAddress - 4, 5, "overflow", "test") ==
          vcp::ClaimResult::Invalid);
    CHECK(registry.reserve(maxAddress - 4, 4, "last-range", "test") ==
          vcp::ClaimResult::Reserved);
    const std::string nulId("patch\0suffix", 12);
    const std::string nulOwner("owner\0suffix", 12);
    CHECK(registry.reserve(0x4000, 1, nulId, "test") ==
          vcp::ClaimResult::Invalid);
    CHECK(registry.reserve(0x4000, 1, "valid-id", nulOwner) ==
          vcp::ClaimResult::Invalid);
    CHECK(registry.size() == 3);
    CHECK(registry.reserve(0x0ff8,12,"overlap-left","test")==vcp::ClaimResult::Conflict);
    CHECK(registry.reserve(0x100c,8,"overlap-right","test")==vcp::ClaimResult::Conflict);
    CHECK(registry.reserve(0x1000,16,"visibility.lod","different-owner")==vcp::ClaimResult::Conflict);
    CHECK(registry.size()==3);

    vcp::PatchRegistry full;
    for (std::size_t index = 0; index < vcp::PatchRegistry::kCapacity; ++index) {
        const auto id = "patch-" + std::to_string(index);
        CHECK(full.reserve(0x10000 + index * 16, 4, id, "test") ==
              vcp::ClaimResult::Reserved);
    }
    CHECK(full.reserve(0x20000, 4, "overflow", "test") == vcp::ClaimResult::Full);
}

void testPatchRegistryConcurrency() {
    vcp::PatchRegistry registry;
    constexpr std::size_t kThreadCount = 16;
    std::array<std::thread, kThreadCount> threads{};
    std::atomic<std::size_t> ready{0};
    std::atomic<bool> start{false};
    std::atomic<std::size_t> reserved{0};
    std::atomic<std::size_t> duplicates{0};

    for (auto& thread : threads) {
        thread = std::thread([&] {
            ready.fetch_add(1, std::memory_order_release);
            while (!start.load(std::memory_order_acquire)) {
                std::this_thread::yield();
            }
            const auto result =
                registry.reserve(0x5000, 8, "one.patch", "parallel");
            if (result == vcp::ClaimResult::Reserved) {
                reserved.fetch_add(1, std::memory_order_relaxed);
            } else if (result == vcp::ClaimResult::Duplicate) {
                duplicates.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }

    while (ready.load(std::memory_order_acquire) != kThreadCount) {
        std::this_thread::yield();
    }
    start.store(true, std::memory_order_release);
    for (auto& thread : threads) {
        thread.join();
    }
    CHECK(reserved.load() == 1);
    CHECK(duplicates.load() == kThreadCount - 1);
    CHECK(registry.size() == 1);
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
    CHECK(window.capacity() == 300);
    CHECK(window.record(1000.0 / 30.0));
    CHECK(window.snapshot().over_33_333_ms == 0);
    CHECK(window.record(std::nextafter(1000.0/30.0,0.0)));
    CHECK(window.record(std::nextafter(1000.0/30.0,std::numeric_limits<double>::infinity())));
    CHECK(window.snapshot().over_33_333_ms==1);
    CHECK(!window.record(std::numeric_limits<double>::quiet_NaN()));
    CHECK(!window.configure(29));
    CHECK(!window.configure(3601));
    CHECK(window.snapshot().sample_count == 3);
    CHECK(window.configure(30));
    CHECK(window.snapshot().sample_count == 0);
    for (int i=1; i<=35; ++i) CHECK(window.record(static_cast<double>(i)));
    CHECK(window.snapshot().sample_count == 30);
    CHECK(window.snapshot().median_ms == 20.0);
    CHECK(window.snapshot().p99_ms == 35.0);
    CHECK(window.configure(30));
    CHECK(window.snapshot().sample_count == 30);
    CHECK(window.configure(3600));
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
    testPatchRegistry();
    testPatchRegistryConcurrency();
    testFrameTimeWindow();
    testBoundedLog();
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

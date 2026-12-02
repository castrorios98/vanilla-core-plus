#include "vcp/config.hpp"
#include "vcp/executable_identity.hpp"
#include "vcp/frame_time_window.hpp"
#include "vcp/log_buffer.hpp"
#include "vcp/patch_registry.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>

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
    testPatchRegistry();
    testFrameTimeWindow();
    testBoundedLog();
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}

// CORE-028 — adapter and configuration integration tests.
//
// Portable and deterministic: no game memory, no hooks, no ASI. Checks stay
// active under NDEBUG; the harness proves it at startup.

#include "vcp/module_adapters.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {

int g_checks = 0;
int g_failures = 0;
int g_suite_failures = 0;

#define VCP_CK(expression)                                                     \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(expression)) {                                                   \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": "      \
                      << #expression << '\n';                                  \
            ++g_failures;                                                      \
            ++g_suite_failures;                                                \
        }                                                                      \
    } while (false)

void closeTo(double actual, double expected, double tolerance, int line) {
    ++g_checks;
    if (!(std::abs(actual - expected) <= tolerance)) {
        std::cerr << "  FAIL " << __FILE__ << ':' << line << ": expected "
                  << expected << " within " << tolerance << ", got " << actual
                  << '\n';
        ++g_failures;
        ++g_suite_failures;
    }
}

bool harnessCountsFalseCondition() {
    int local_failures = 0;
#define LOCAL_CK(expression)                                                   \
    do {                                                                       \
        if (!(expression)) {                                                   \
            ++local_failures;                                                  \
        }                                                                      \
    } while (false)
    LOCAL_CK(false);
#undef LOCAL_CK
    return local_failures == 1;
}

constexpr std::string_view kMinimalIni = "[Core]\nSchemaVersion=1\n";

constexpr std::string_view kFullIni =
    "[Core]\r\nSchemaVersion = 1\r\n"
    "[Modules]\r\n"
    "Diagnostics = diagnostic\r\n"
    "FramePacing = active\r\n"
    "GameTimer = active\r\n"
    "Streaming = active\r\n"
    "Limits = active\r\n"
    "[FrameRate]\r\n"
    "ReferenceFps = 30\r\n"
    "PerFrameDeceleration = 1.5 ; project value\r\n"
    "Model = exponential\r\n"
    "[Streaming]\r\n"
    "InstalledRamMiB = 2048\r\n"
    "ReservedMiB = 768 ; OS and drivers\r\n"
    "AddressSpaceMiB = 2048\r\n"
    "StreamingSharePercent = 60\r\n"
    "MinimumStreamingMiB = 96\r\n"
    "[Limits]\r\n"
    "OriginalCapacity = 50000\r\n"
    "RequestedCapacity = 100000\r\n"
    "ElementSizeBytes = 16\r\n"
    "AvailableBytes = 1600000\r\n";

vcp::Config allActive() {
    vcp::Config config{};
    config.modules[static_cast<std::size_t>(vcp::ModuleId::FramePacing)] =
        vcp::ModuleMode::Active;
    config.modules[static_cast<std::size_t>(vcp::ModuleId::GameTimer)] =
        vcp::ModuleMode::Active;
    config.modules[static_cast<std::size_t>(vcp::ModuleId::Streaming)] =
        vcp::ModuleMode::Active;
    config.modules[static_cast<std::size_t>(vcp::ModuleId::Limits)] =
        vcp::ModuleMode::Active;
    config.limits.original_capacity = 50000;
    config.limits.requested_capacity = 100000;
    config.limits.element_size_bytes = 16;
    config.limits.available_bytes = 1600000;
    return config;
}

constexpr vcp::SignatureAccreditation kAccredited{true, 7};

struct AllocatorLog {
    int calls{0};
    std::uint64_t bytes{0};
    bool result{true};
};

bool allocator(std::uint64_t bytes, void* context) noexcept {
    auto* log = static_cast<AllocatorLog*>(context);
    ++log->calls;
    log->bytes = bytes;
    return log->result;
}

void suiteA01DefaultsAreInert() {
    vcp::ModuleAdapters adapters;
    adapters.configure(vcp::Config{}, vcp::SignatureAccreditation{});

    VCP_CK(adapters.frameRate().state == vcp::AdapterState::Disabled);
    VCP_CK(adapters.gameTimer().state == vcp::AdapterState::Disabled);
    VCP_CK(adapters.streaming().state == vcp::AdapterState::Disabled);
    VCP_CK(adapters.limits().state == vcp::AdapterState::Disabled);
    VCP_CK(!adapters.frameRate().hooks_installed);
    VCP_CK(!adapters.frameRateScale(50.0 / 30.0).ok());
    VCP_CK(!adapters.advanceClock(33.3));
    VCP_CK(adapters.clock().frames() == 0);
    VCP_CK(!adapters.budget().ok());
    VCP_CK(adapters.expandLimit(allocator, nullptr) == vcp::CapacityStatus::NotConfigured);
}

void suiteA02BlockedWithoutAccreditation() {
    vcp::ModuleAdapters adapters;
    adapters.configure(allActive(), vcp::SignatureAccreditation{});

    VCP_CK(adapters.frameRate().state == vcp::AdapterState::Blocked);
    VCP_CK(adapters.gameTimer().state == vcp::AdapterState::Blocked);
    VCP_CK(adapters.streaming().state == vcp::AdapterState::Blocked);
    VCP_CK(adapters.limits().state == vcp::AdapterState::Blocked);

    // Blocked is inert, not a degraded mode.
    VCP_CK(!adapters.frameRateScale(50.0 / 30.0).ok());
    VCP_CK(!adapters.advanceClock(33.3));
    VCP_CK(adapters.clock().frames() == 0);
    VCP_CK(!adapters.budget().ok());
    AllocatorLog log;
    VCP_CK(adapters.expandLimit(allocator, &log) == vcp::CapacityStatus::NotConfigured);
    VCP_CK(log.calls == 0);
    VCP_CK(adapters.clock().total_ms() == 0.0);
}

void suiteA03ProfileIdIsRequired() {
    vcp::ModuleAdapters adapters;
    adapters.configure(allActive(), vcp::SignatureAccreditation{true, 0});
    VCP_CK(adapters.frameRate().state == vcp::AdapterState::Blocked);
    VCP_CK(adapters.gameTimer().state == vcp::AdapterState::Blocked);
    VCP_CK(adapters.streaming().state == vcp::AdapterState::Blocked);
    VCP_CK(adapters.limits().state == vcp::AdapterState::Blocked);
    VCP_CK(!adapters.frameRateScale(50.0 / 30.0).ok());
}

void suiteA04ActiveWithAccreditation() {
    vcp::ModuleAdapters adapters;
    adapters.configure(allActive(), kAccredited);

    VCP_CK(adapters.frameRate().state == vcp::AdapterState::Active);
    VCP_CK(adapters.gameTimer().state == vcp::AdapterState::Active);
    VCP_CK(adapters.streaming().state == vcp::AdapterState::Active);
    VCP_CK(adapters.limits().state == vcp::AdapterState::Active);
    VCP_CK(!adapters.frameRate().hooks_installed);

    closeTo(adapters.frameRateScale(50.0 / 30.0).scale, 1.0, 1e-12, __LINE__);
    closeTo(adapters.frameRateScale(50.0 / 40.0).scale, 0.75, 1e-12, __LINE__);
    closeTo(adapters.frameRateScale(50.0 / 60.0).scale, 0.5, 1e-12, __LINE__);
    VCP_CK(!adapters.frameRateScale(0.0).ok());

    // The documented defect reproduced and corrected through the adapter.
    for (int i = 0; i < 2500; ++i) {
        VCP_CK(adapters.advanceClock(0.4));
    }
    closeTo(adapters.clock().total_ms(), 1000.0, 1e-9, __LINE__);

    const auto budget = adapters.budget();
    VCP_CK(budget.ok());
    VCP_CK(budget.streaming_mib == 768);
    VCP_CK(budget.resident_mib == 512);

    AllocatorLog log;
    VCP_CK(adapters.expandLimit(allocator, &log) == vcp::CapacityStatus::Ok);
    VCP_CK(log.calls == 1);
    VCP_CK(log.bytes == 1600000);
}

void suiteA05DiagnosticNeverMutates() {
    vcp::Config config = allActive();
    config.modules[static_cast<std::size_t>(vcp::ModuleId::FramePacing)] =
        vcp::ModuleMode::Diagnostic;
    config.modules[static_cast<std::size_t>(vcp::ModuleId::Streaming)] =
        vcp::ModuleMode::Diagnostic;

    vcp::ModuleAdapters adapters;
    adapters.configure(config, kAccredited);
    VCP_CK(adapters.frameRate().state == vcp::AdapterState::Prepared);
    VCP_CK(adapters.streaming().state == vcp::AdapterState::Prepared);
    VCP_CK(!adapters.frameRateScale(50.0 / 30.0).ok());
    VCP_CK(!adapters.budget().ok());
    VCP_CK(adapters.gameTimer().state == vcp::AdapterState::Active);
}

void suiteA06ModulesAreIndependent() {
    vcp::Config config{};
    config.modules[static_cast<std::size_t>(vcp::ModuleId::FramePacing)] =
        vcp::ModuleMode::Active;

    vcp::ModuleAdapters adapters;
    adapters.configure(config, kAccredited);
    VCP_CK(adapters.frameRate().state == vcp::AdapterState::Active);
    VCP_CK(adapters.gameTimer().state == vcp::AdapterState::Disabled);
    VCP_CK(adapters.streaming().state == vcp::AdapterState::Disabled);
    VCP_CK(adapters.limits().state == vcp::AdapterState::Disabled);
    VCP_CK(adapters.frameRateScale(50.0 / 30.0).ok());
    VCP_CK(!adapters.advanceClock(33.3));
    VCP_CK(!adapters.budget().ok());
}

void suiteA07IniIntegration() {
    const auto parsed = vcp::parseConfig(kFullIni);
    VCP_CK(static_cast<bool>(parsed));
    if (!parsed) {
        std::cerr << "  INFO parse error: "
                  << vcp::configErrorMessage(parsed.error) << " line " << parsed.line
                  << '\n';
        return;
    }

    const auto& config = parsed.config;
    VCP_CK(config.mode(vcp::ModuleId::FramePacing) == vcp::ModuleMode::Active);
    VCP_CK(config.mode(vcp::ModuleId::GameTimer) == vcp::ModuleMode::Active);
    VCP_CK(config.mode(vcp::ModuleId::Streaming) == vcp::ModuleMode::Active);
    VCP_CK(config.mode(vcp::ModuleId::Limits) == vcp::ModuleMode::Active);
    VCP_CK(config.mode(vcp::ModuleId::Visibility) == vcp::ModuleMode::Disabled);

    closeTo(config.frame_rate.reference_fps, 30.0, 0.0, __LINE__);
    closeTo(config.frame_rate.per_frame_deceleration, 1.5, 0.0, __LINE__);
    VCP_CK(config.frame_rate.exponential);
    VCP_CK(config.streaming.installed_ram_mib == 2048);
    VCP_CK(config.streaming.reserved_mib == 768);
    VCP_CK(config.streaming.streaming_share_percent == 60);
    VCP_CK(config.limits.original_capacity == 50000);
    VCP_CK(config.limits.requested_capacity == 100000);
    VCP_CK(config.limits.element_size_bytes == 16);
    VCP_CK(config.limits.available_bytes == 1600000);

    vcp::ModuleAdapters adapters;
    adapters.configure(config, kAccredited);
    VCP_CK(adapters.frameRate().state == vcp::AdapterState::Active);
    VCP_CK(adapters.gameTimer().state == vcp::AdapterState::Active);
    VCP_CK(adapters.streaming().state == vcp::AdapterState::Active);
    VCP_CK(adapters.limits().state == vcp::AdapterState::Active);
    closeTo(adapters.frameRateScale(50.0 / 30.0).scale, 1.0, 1e-12, __LINE__);
    VCP_CK(adapters.advanceClock(33.3));
    VCP_CK(adapters.budget().ok());

    AllocatorLog log;
    VCP_CK(adapters.expandLimit(allocator, &log) == vcp::CapacityStatus::Ok);
    VCP_CK(log.bytes == 1600000);
}

void suiteA08IniDefaults() {
    const auto parsed = vcp::parseConfig(kMinimalIni);
    VCP_CK(static_cast<bool>(parsed));
    const auto& config = parsed.config;
    VCP_CK(config.mode(vcp::ModuleId::Diagnostics) == vcp::ModuleMode::Diagnostic);
    VCP_CK(config.mode(vcp::ModuleId::FramePacing) == vcp::ModuleMode::Disabled);
    VCP_CK(config.mode(vcp::ModuleId::GameTimer) == vcp::ModuleMode::Disabled);
    VCP_CK(config.mode(vcp::ModuleId::Streaming) == vcp::ModuleMode::Disabled);
    VCP_CK(config.mode(vcp::ModuleId::Limits) == vcp::ModuleMode::Disabled);
    closeTo(config.frame_rate.reference_fps, 30.0, 0.0, __LINE__);
    closeTo(config.frame_rate.per_frame_deceleration, 0.9, 0.0, __LINE__);
    VCP_CK(!config.frame_rate.exponential);
    VCP_CK(config.streaming.installed_ram_mib == 2048);
    VCP_CK(config.streaming.reserved_mib == 768);
    VCP_CK(config.streaming.address_space_mib == 2048);
    VCP_CK(config.streaming.streaming_share_percent == 60);
    VCP_CK(config.streaming.minimum_streaming_mib == 96);
    VCP_CK(config.limits.original_capacity == 0);
    VCP_CK(config.limits.requested_capacity == 0);
}

void expectError(std::string_view ini, vcp::ConfigError expected, int line) {
    const auto parsed = vcp::parseConfig(ini);
    ++g_checks;
    if (parsed || parsed.error != expected) {
        std::cerr << "  FAIL " << __FILE__ << ':' << line << ": expected error "
                  << static_cast<int>(expected) << ", got "
                  << static_cast<int>(parsed.error) << " at line " << parsed.line
                  << '\n';
        ++g_failures;
        ++g_suite_failures;
    }
}

void suiteA09InvalidConfiguration() {
    expectError("[Core]\nSchemaVersion=1\n[Graphics]\nFoo=1\n",
                vcp::ConfigError::InvalidSection, __LINE__);
    expectError("[Core]\nSchemaVersion=1\n[FrameRate]\nBogus=1\n",
                vcp::ConfigError::UnknownKey, __LINE__);
    expectError("[Core]\nSchemaVersion=1\n[FrameRate]\nReferenceFps=60\n",
                vcp::ConfigError::InvalidValue, __LINE__);
    expectError("[Core]\nSchemaVersion=1\n[FrameRate]\nReferenceFps=thirty\n",
                vcp::ConfigError::InvalidValue, __LINE__);
    expectError("[Core]\nSchemaVersion=1\n[FrameRate]\nPerFrameDeceleration=0\n",
                vcp::ConfigError::InvalidValue, __LINE__);
    expectError("[Core]\nSchemaVersion=1\n[FrameRate]\nModel=quadratic\n",
                vcp::ConfigError::InvalidValue, __LINE__);
    expectError("[Core]\nSchemaVersion=1\n[FrameRate]\nModel=linear\nModel=linear\n",
                vcp::ConfigError::DuplicateKey, __LINE__);
    expectError("[Core]\nSchemaVersion=1\n[Streaming]\nStreamingSharePercent=5\n",
                vcp::ConfigError::InvalidValue, __LINE__);
    expectError("[Core]\nSchemaVersion=1\n[Streaming]\nInstalledRamMiB=1024\n"
                "ReservedMiB=1024\n",
                vcp::ConfigError::InvalidValue, __LINE__);
    expectError("[Core]\nSchemaVersion=1\n[Streaming]\nInstalledRamMiB=100\n",
                vcp::ConfigError::InvalidValue, __LINE__);
    expectError("[Core]\nSchemaVersion=1\n[Streaming]\nReservedMiB=1\nReservedMiB=1\n",
                vcp::ConfigError::DuplicateKey, __LINE__);
    expectError("[Core]\nSchemaVersion=1\n[Limits]\nOriginalCapacity=0\n",
                vcp::ConfigError::InvalidValue, __LINE__);
    expectError("[Core]\nSchemaVersion=1\n[Limits]\nOriginalCapacity=50000\n"
                "RequestedCapacity=40000\nElementSizeBytes=16\n",
                vcp::ConfigError::InvalidValue, __LINE__);
    expectError("[Core]\nSchemaVersion=1\n[Limits]\nOriginalCapacity=50000\n"
                "ElementSizeBytes=0\n",
                vcp::ConfigError::InvalidValue, __LINE__);
    expectError("[Core]\nSchemaVersion=1\n[Limits]\nAvailableBytes=1099511627777\n",
                vcp::ConfigError::InvalidValue, __LINE__);
    expectError("[Core]\nSchemaVersion=1\n[Limits]\nCapacity=50000\n",
                vcp::ConfigError::UnknownKey, __LINE__);
    expectError("[Core]\nSchemaVersion=1\n[Modules]\nGameTimer=always\n",
                vcp::ConfigError::InvalidValue, __LINE__);
    expectError("[Core]\nSchemaVersion=2\n", vcp::ConfigError::UnsupportedSchemaVersion,
                __LINE__);
}

void suiteA10Reconfiguration() {
    vcp::ModuleAdapters adapters;
    adapters.configure(allActive(), kAccredited);
    VCP_CK(adapters.advanceClock(100.0));
    const auto before = adapters.clock().total_ms();

    // Losing accreditation must stop computation but never rewind the clock.
    adapters.configure(allActive(), vcp::SignatureAccreditation{});
    VCP_CK(adapters.frameRate().state == vcp::AdapterState::Blocked);
    VCP_CK(adapters.clock().total_ms() == before);
    VCP_CK(!adapters.advanceClock(100.0));
    VCP_CK(adapters.clock().total_ms() == before);

    // Disabling stops computation too.
    adapters.configure(vcp::Config{}, kAccredited);
    VCP_CK(adapters.gameTimer().state == vcp::AdapterState::Disabled);
    VCP_CK(adapters.clock().total_ms() == before);
}

} // namespace

int main() {
    std::cout << "CORE-028 - adapters and configuration (C++17)\n";
#ifdef NDEBUG
    std::cout << "build: NDEBUG defined (Release-style)\n";
#else
    std::cout << "build: assertions enabled (Debug-style)\n";
#endif
    std::cout << '\n';

    VCP_CK(harnessCountsFalseCondition());

    std::cout << "INI parsing and defaults\n";
    suiteA07IniIntegration();
    suiteA08IniDefaults();
    suiteA09InvalidConfiguration();

    std::cout << "adapter gating\n";
    suiteA01DefaultsAreInert();
    suiteA02BlockedWithoutAccreditation();
    suiteA03ProfileIdIsRequired();
    suiteA05DiagnosticNeverMutates();
    suiteA06ModulesAreIndependent();
    suiteA10Reconfiguration();

    std::cout << "active behavior with a synthetic accreditation\n";
    suiteA04ActiveWithAccreditation();

    std::cout << '\n';
    if (g_failures != 0) {
        std::cerr << "CORE-028: FAILED - " << g_failures << " of " << g_checks
                  << " checks failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "CORE-028: ok - " << g_checks << " checks, 0 failed\n";
    return EXIT_SUCCESS;
}

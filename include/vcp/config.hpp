#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "vcp/diagnostics_session.hpp"
#include "vcp/frame_pacing.hpp"
#include "vcp/game_diagnostics.hpp"
#include "vcp/streaming_budget.hpp"
#include "vcp/streaming_scheduler.hpp"

namespace vcp {

enum class ModuleMode {
    Disabled,
    Diagnostic,
    Active,
};

enum class ModuleId : std::size_t {
    Diagnostics,
    Visibility,
    Streaming,
    Limits,
    FramePacing,
    GameTimer,
    Count,
};

// Settings consumed by the portable modules; activation stays in [Modules].
struct FrameRateSettings {
    // The project reference is 30 Hz and the correction is normalized to it, so
    // another value is rejected instead of silently changing the baseline.
    double reference_fps{30.0};
    // Vanilla decrement per reference frame (the documented `0.9f`-style value).
    double per_frame_deceleration{0.9};
    bool exponential{false};
    // VIGIL-001 frame pacer: spin phase and learned overshoot cap.
    double pacing_spin_ms{1.5};
    double pacing_correction_ms{12.0};
};

struct LimitSettings {
    // The original capacity must come from an accredited profile; the requested
    // capacity is what the adapter would expand to once that profile exists.
    std::uint64_t original_capacity{0};
    std::uint64_t requested_capacity{0};
    std::uint32_t element_size_bytes{0};
    std::uint64_t available_bytes{0};
};

struct GameDiagnosticsSettings {
    bool enabled{false};
    DiagnosticsConfig thresholds{};
    DiagnosticsLogConfig log{};
};

// CORE-050 — optional host accreditation. When both fields are set, the ASI
// admits the diagnostic native source only if the observed host executable
// fingerprint matches ExpectedSha256 exactly (plus the PE fields it inspects).
struct HostBuildSettings {
    bool configured{false};
    // Non-zero: an accreditation without an identity is not an accreditation.
    std::uint32_t profile_id{0};
    std::array<std::uint8_t, 32> expected_sha256{};
};

struct Config {
    std::array<ModuleMode, static_cast<std::size_t>(ModuleId::Count)> modules{
        ModuleMode::Diagnostic,
        ModuleMode::Disabled,
        ModuleMode::Disabled,
        ModuleMode::Disabled,
        ModuleMode::Disabled,
        ModuleMode::Disabled,
    };
    std::size_t frame_time_window{300};
    FrameRateSettings frame_rate{};
    StreamingBudgetConfig streaming{};
    StreamingSchedulerConfig stream_scheduler{};
    LimitSettings limits{};
    GameDiagnosticsSettings game_diagnostics{};
    HostBuildSettings host_build{};

    ModuleMode mode(ModuleId module) const noexcept;
};

constexpr std::uint32_t kConfigSchemaVersion = 1;

enum class ConfigError {
    None,
    InputTooLarge,
    LineTooLong,
    EmbeddedNull,
    InvalidSection,
    InvalidEntry,
    UnknownKey,
    DuplicateKey,
    InvalidValue,
    MissingSchemaVersion,
    UnsupportedSchemaVersion,
};

struct ConfigParseResult {
    Config config{};
    ConfigError error{ConfigError::None};
    std::size_t line{0};

    explicit operator bool() const noexcept {
        return error == ConfigError::None;
    }
};

ConfigParseResult parseConfig(std::string_view text) noexcept;
std::string_view configErrorMessage(ConfigError error) noexcept;

} // namespace vcp

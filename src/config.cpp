#include "vcp/config.hpp"

#include <charconv>
#include <cmath>

#include "vcp/capacity_limit.hpp"

namespace vcp {
namespace {

constexpr std::size_t kMaxInputBytes = 16 * 1024;
constexpr std::size_t kMaxLineBytes = 256;
constexpr std::string_view kUtf8Bom{"\xEF\xBB\xBF", 3};

std::string_view trim(std::string_view value) noexcept {
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t' ||
                              value.front() == '\r')) {
        value.remove_prefix(1);
    }
    while (!value.empty() && (value.back() == ' ' || value.back() == '\t' ||
                              value.back() == '\r')) {
        value.remove_suffix(1);
    }
    return value;
}

std::string_view stripInlineComment(std::string_view value) noexcept {
    for (std::size_t index = 0; index < value.size(); ++index) {
        if ((value[index] == ';' || value[index] == '#') &&
            (index == 0 || value[index - 1] == ' ' || value[index - 1] == '\t')) {
            return trim(value.substr(0, index));
        }
    }
    return trim(value);
}

bool parseMode(std::string_view value, ModuleMode& mode) noexcept {
    if (value == "disabled") {
        mode = ModuleMode::Disabled;
        return true;
    }
    if (value == "diagnostic") {
        mode = ModuleMode::Diagnostic;
        return true;
    }
    if (value == "active") {
        mode = ModuleMode::Active;
        return true;
    }
    return false;
}

bool parseUnsigned(std::string_view value, std::uint64_t minimum,
                   std::uint64_t maximum, std::uint64_t& out) noexcept {
    std::uint64_t parsed = 0;
    const auto conversion =
        std::from_chars(value.data(), value.data() + value.size(), parsed);
    if (conversion.ec != std::errc{} ||
        conversion.ptr != value.data() + value.size() || parsed < minimum ||
        parsed > maximum) {
        return false;
    }
    out = parsed;
    return true;
}

bool parseFloating(std::string_view value, double& out) noexcept {    double parsed = 0.0;
    const auto conversion =
        std::from_chars(value.data(), value.data() + value.size(), parsed);
    if (conversion.ec != std::errc{} ||
        conversion.ptr != value.data() + value.size() ||
        !std::isfinite(parsed)) {
        return false;
    }
    out = parsed;
    return true;
}

bool parseSha256(std::string_view value, std::array<std::uint8_t, 32>& out) noexcept {
    if (value.size() != 64) {
        return false;
    }
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < out.size(); ++i) {
        const int high = nibble(value[2 * i]);
        const int low = nibble(value[2 * i + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        out[i] = static_cast<std::uint8_t>((high << 4) | low);
    }
    return true;
}

ConfigError setModule(Config& config, std::string_view key, std::string_view value,
                      std::array<bool, static_cast<std::size_t>(ModuleId::Count)>& seen) noexcept {
    ModuleId id{};
    if (key == "Diagnostics") {
        id = ModuleId::Diagnostics;
    } else if (key == "Visibility") {
        id = ModuleId::Visibility;
    } else if (key == "Streaming") {
        id = ModuleId::Streaming;
    } else if (key == "Limits") {
        id = ModuleId::Limits;
    } else if (key == "FramePacing") {
        id = ModuleId::FramePacing;
    } else if (key == "GameTimer") {
        id = ModuleId::GameTimer;
    } else {
        return ConfigError::UnknownKey;
    }

    const auto index = static_cast<std::size_t>(id);
    if (seen[index]) {
        return ConfigError::DuplicateKey;
    }
    if (!parseMode(value, config.modules[index])) {
        return ConfigError::InvalidValue;
    }
    seen[index] = true;
    return ConfigError::None;
}

} // namespace

ModuleMode Config::mode(ModuleId module) const noexcept {
    return modules[static_cast<std::size_t>(module)];
}

ConfigParseResult parseConfig(std::string_view text) noexcept {
    ConfigParseResult result{};
    Config staged{};
    if (text.size() > kMaxInputBytes) {
        result.error = ConfigError::InputTooLarge;
        return result;
    }

    enum class Section {
        None,
        Core,
        Modules,
        Diagnostics,
        FrameRate,
        Streaming,
        Limits,
        GameDiagnostics,
        HostBuild,
    };

    if (text.substr(0, kUtf8Bom.size()) == kUtf8Bom) {
        text.remove_prefix(kUtf8Bom.size());
    }

    Section section = Section::None;
    std::array<bool, static_cast<std::size_t>(ModuleId::Count)> moduleKeysSeen{};
    bool frameTimeWindowSeen = false;
    bool schemaVersionSeen = false;

    bool referenceFpsSeen = false;
    bool decelerationSeen = false;
    bool modelSeen = false;
    bool pacingSpinSeen = false;
    bool pacingCorrectionSeen = false;
    bool streamingKeysSeen[8]{};
    std::size_t streamingLine = 0;

    bool limitKeysSeen[4]{};
    bool limitsSectionUsed = false;
    std::size_t limitsLine = 0;

    bool gd_keys_seen[14]{};
    bool gd_section_used = false;
    std::size_t gd_line = 0;

    bool hb_keys_seen[2]{};
    bool hb_section_used = false;
    std::size_t hb_line = 0;

    std::size_t lineNumber = 0;

    while (!text.empty()) {
        ++lineNumber;
        const auto newline = text.find('\n');
        auto line = text.substr(0, newline);
        text = newline == std::string_view::npos ? std::string_view{} : text.substr(newline + 1);

        if (line.size() > kMaxLineBytes) {
            result.error = ConfigError::LineTooLong;
            result.line = lineNumber;
            return result;
        }
        if (line.find('\0') != std::string_view::npos) {
            result.error = ConfigError::EmbeddedNull;
            result.line = lineNumber;
            return result;
        }

        line = trim(line);
        if (line.empty() || line.front() == ';' || line.front() == '#') {
            continue;
        }

        line = stripInlineComment(line);
        if (line.empty()) {
            continue;
        }

        if (line.front() == '[' && line.back() == ']') {
            const auto name = trim(line.substr(1, line.size() - 2));
            if (name == "Core") {
                section = Section::Core;
            } else if (name == "Modules") {
                section = Section::Modules;
            } else if (name == "Diagnostics") {
                section = Section::Diagnostics;
            } else if (name == "FrameRate") {
                section = Section::FrameRate;
            } else if (name == "Streaming") {
                section = Section::Streaming;
            } else if (name == "Limits") {
                section = Section::Limits;
            } else if (name == "GameDiagnostics") {
                section = Section::GameDiagnostics;
            } else if (name == "HostBuild") {
                section = Section::HostBuild;
            } else {
                result.error = ConfigError::InvalidSection;
                result.line = lineNumber;
                return result;
            }
            continue;
        }

        const auto equals = line.find('=');
        if (equals == std::string_view::npos || section == Section::None) {
            result.error = ConfigError::InvalidEntry;
            result.line = lineNumber;
            return result;
        }

        const auto key = trim(line.substr(0, equals));
        const auto value = stripInlineComment(line.substr(equals + 1));
        if (key.empty() || value.empty()) {
            result.error = ConfigError::InvalidEntry;
            result.line = lineNumber;
            return result;
        }

        ConfigError error = ConfigError::None;
        if (section == Section::Core) {
            if (key != "SchemaVersion") {
                error = ConfigError::UnknownKey;
            } else if (schemaVersionSeen) {
                error = ConfigError::DuplicateKey;
            } else {
                std::uint32_t version = 0;
                const auto conversion = std::from_chars(
                    value.data(), value.data() + value.size(), version);
                if (conversion.ec != std::errc{} ||
                    conversion.ptr != value.data() + value.size()) {
                    error = ConfigError::InvalidValue;
                } else if (version != kConfigSchemaVersion) {
                    error = ConfigError::UnsupportedSchemaVersion;
                } else {
                    schemaVersionSeen = true;
                }
            }
        } else if (section == Section::Modules) {
            error = setModule(staged, key, value, moduleKeysSeen);
        } else if (section == Section::FrameRate) {
            if (key == "ReferenceFps") {
                if (referenceFpsSeen) {
                    error = ConfigError::DuplicateKey;
                } else {
                    referenceFpsSeen = true;
                    double parsed = 0.0;
                    if (!parseFloating(value, parsed) || parsed != 30.0) {
                        error = ConfigError::InvalidValue;
                    } else {
                        staged.frame_rate.reference_fps = parsed;
                    }
                }
            } else if (key == "PerFrameDeceleration") {
                if (decelerationSeen) {
                    error = ConfigError::DuplicateKey;
                } else {
                    decelerationSeen = true;
                    double parsed = 0.0;
                    if (!parseFloating(value, parsed) || parsed < 0.01 || parsed > 10.0) {
                        error = ConfigError::InvalidValue;
                    } else {
                        staged.frame_rate.per_frame_deceleration = parsed;
                    }
                }
            } else if (key == "Model") {
                if (modelSeen) {
                    error = ConfigError::DuplicateKey;
                } else {
                    modelSeen = true;
                    if (value == "linear") {
                        staged.frame_rate.exponential = false;
                    } else if (value == "exponential") {
                        staged.frame_rate.exponential = true;
                    } else {
                        error = ConfigError::InvalidValue;
                    }
                }
            } else if (key == "PacingSpinMillis") {
                if (pacingSpinSeen) {
                    error = ConfigError::DuplicateKey;
                } else {
                    pacingSpinSeen = true;
                    double parsed = 0.0;
                    if (!parseFloating(value, parsed) || parsed < 0.0 || parsed > 5.0) {
                        error = ConfigError::InvalidValue;
                    } else {
                        staged.frame_rate.pacing_spin_ms = parsed;
                    }
                }
            } else if (key == "PacingCorrectionMillis") {
                if (pacingCorrectionSeen) {
                    error = ConfigError::DuplicateKey;
                } else {
                    pacingCorrectionSeen = true;
                    double parsed = 0.0;
                    if (!parseFloating(value, parsed) || parsed < 0.0 || parsed > 20.0) {
                        error = ConfigError::InvalidValue;
                    } else {
                        staged.frame_rate.pacing_correction_ms = parsed;
                    }
                }
            } else {
                error = ConfigError::UnknownKey;
            }
        } else if (section == Section::Streaming) {
            streamingLine = lineNumber;
            std::uint64_t parsed = 0;
            if (key == "InstalledRamMiB") {
                if (streamingKeysSeen[0]) {
                    error = ConfigError::DuplicateKey;
                } else {
                    streamingKeysSeen[0] = true;
                    if (!parseUnsigned(value, 512, 16384, parsed)) {
                        error = ConfigError::InvalidValue;
                    } else {
                        staged.streaming.installed_ram_mib = parsed;
                    }
                }
            } else if (key == "ReservedMiB") {
                if (streamingKeysSeen[1]) {
                    error = ConfigError::DuplicateKey;
                } else {
                    streamingKeysSeen[1] = true;
                    if (!parseUnsigned(value, 0, 16384, parsed)) {
                        error = ConfigError::InvalidValue;
                    } else {
                        staged.streaming.reserved_mib = parsed;
                    }
                }
            } else if (key == "AddressSpaceMiB") {
                if (streamingKeysSeen[2]) {
                    error = ConfigError::DuplicateKey;
                } else {
                    streamingKeysSeen[2] = true;
                    if (!parseUnsigned(value, 1024, 3072, parsed)) {
                        error = ConfigError::InvalidValue;
                    } else {
                        staged.streaming.address_space_mib = parsed;
                    }
                }
            } else if (key == "StreamingSharePercent") {
                if (streamingKeysSeen[3]) {
                    error = ConfigError::DuplicateKey;
                } else {
                    streamingKeysSeen[3] = true;
                    if (!parseUnsigned(value, 1, 100, parsed)) {
                        error = ConfigError::InvalidValue;
                    } else {
                        staged.streaming.streaming_share_percent =
                            static_cast<std::uint32_t>(parsed);
                    }
                }
            } else if (key == "MinimumStreamingMiB") {
                if (streamingKeysSeen[4]) {
                    error = ConfigError::DuplicateKey;
                } else {
                    streamingKeysSeen[4] = true;
                    if (!parseUnsigned(value, 0, 2048, parsed)) {
                        error = ConfigError::InvalidValue;
                    } else {
                        staged.streaming.minimum_streaming_mib = parsed;
                    }
                }
            } else if (key == "RequestsPerFrame") {
                if (streamingKeysSeen[5]) {
                    error = ConfigError::DuplicateKey;
                } else {
                    streamingKeysSeen[5] = true;
                    if (!parseUnsigned(value, 1, 32, parsed)) {
                        error = ConfigError::InvalidValue;
                    } else {
                        staged.stream_scheduler.requests_per_frame =
                            static_cast<std::uint16_t>(parsed);
                    }
                }
            } else if (key == "FrameBudgetMicros") {
                if (streamingKeysSeen[6]) {
                    error = ConfigError::DuplicateKey;
                } else {
                    streamingKeysSeen[6] = true;
                    if (!parseUnsigned(value, 100, 20000, parsed)) {
                        error = ConfigError::InvalidValue;
                    } else {
                        staged.stream_scheduler.frame_budget_us =
                            static_cast<std::uint32_t>(parsed);
                    }
                }
            } else if (key == "EvictBelowPercent") {
                if (streamingKeysSeen[7]) {
                    error = ConfigError::DuplicateKey;
                } else {
                    streamingKeysSeen[7] = true;
                    if (!parseUnsigned(value, 50, 95, parsed)) {
                        error = ConfigError::InvalidValue;
                    } else {
                        staged.stream_scheduler.evict_below_percent =
                            static_cast<std::uint8_t>(parsed);
                    }
                }
            } else {
                error = ConfigError::UnknownKey;
            }
        } else if (section == Section::Limits) {
            limitsSectionUsed = true;
            limitsLine = lineNumber;
            std::uint64_t parsed = 0;
            if (key == "OriginalCapacity") {
                if (limitKeysSeen[0]) {
                    error = ConfigError::DuplicateKey;
                } else {
                    limitKeysSeen[0] = true;
                    if (!parseUnsigned(value, 1, 10000000, parsed)) {
                        error = ConfigError::InvalidValue;
                    } else {
                        staged.limits.original_capacity = parsed;
                    }
                }
            } else if (key == "RequestedCapacity") {
                if (limitKeysSeen[1]) {
                    error = ConfigError::DuplicateKey;
                } else {
                    limitKeysSeen[1] = true;
                    if (!parseUnsigned(value, 1, 10000000, parsed)) {
                        error = ConfigError::InvalidValue;
                    } else {
                        staged.limits.requested_capacity = parsed;
                    }
                }
            } else if (key == "ElementSizeBytes") {
                if (limitKeysSeen[2]) {
                    error = ConfigError::DuplicateKey;
                } else {
                    limitKeysSeen[2] = true;
                    if (!parseUnsigned(value, 1, 4096, parsed)) {
                        error = ConfigError::InvalidValue;
                    } else {
                        staged.limits.element_size_bytes =
                            static_cast<std::uint32_t>(parsed);
                    }
                }
            } else if (key == "AvailableBytes") {
                if (limitKeysSeen[3]) {
                    error = ConfigError::DuplicateKey;
                } else {
                    limitKeysSeen[3] = true;
                    if (!parseUnsigned(value, 0, std::uint64_t{1} << 40, parsed)) {
                        error = ConfigError::InvalidValue;
                    } else {
                        staged.limits.available_bytes = parsed;
                    }
                }
            } else {
                error = ConfigError::UnknownKey;
            }
        } else if (section == Section::GameDiagnostics) {
            gd_section_used = true;
            gd_line = lineNumber;
            if (key == "Enabled") {
                if (gd_keys_seen[0]) error = ConfigError::DuplicateKey;
                else {
                    gd_keys_seen[0] = true;
                    std::uint64_t parsed = 0;
                    if (!parseUnsigned(value, 0, 1, parsed)) error = ConfigError::InvalidValue;
                    else staged.game_diagnostics.enabled = (parsed == 1);
                }
            } else if (key == "TargetFps") {
                if (gd_keys_seen[1]) error = ConfigError::DuplicateKey;
                else {
                    gd_keys_seen[1] = true;
                    double parsed = 0.0;
                    if (!parseFloating(value, parsed) || parsed < 1.0 || parsed > 1000.0) error = ConfigError::InvalidValue;
                    else staged.game_diagnostics.thresholds.target_fps = parsed;
                }
            } else if (key == "MinFps") {
                if (gd_keys_seen[2]) error = ConfigError::DuplicateKey;
                else {
                    gd_keys_seen[2] = true;
                    double parsed = 0.0;
                    if (!parseFloating(value, parsed) || parsed <= 0.0) error = ConfigError::InvalidValue;
                    else staged.game_diagnostics.thresholds.min_fps = parsed;
                }
            } else if (key == "RecoveryFps") {
                if (gd_keys_seen[3]) error = ConfigError::DuplicateKey;
                else {
                    gd_keys_seen[3] = true;
                    double parsed = 0.0;
                    if (!parseFloating(value, parsed) || parsed <= 0.0) error = ConfigError::InvalidValue;
                    else staged.game_diagnostics.thresholds.recovery_fps = parsed;
                }
            } else if (key == "SpikeMillis") {
                if (gd_keys_seen[4]) error = ConfigError::DuplicateKey;
                else {
                    gd_keys_seen[4] = true;
                    double parsed = 0.0;
                    if (!parseFloating(value, parsed) || parsed <= 0.0) error = ConfigError::InvalidValue;
                    else staged.game_diagnostics.thresholds.spike_ms = parsed;
                }
            } else if (key == "SpikeRepeats") {
                if (gd_keys_seen[5]) error = ConfigError::DuplicateKey;
                else {
                    gd_keys_seen[5] = true;
                    std::uint64_t parsed = 0;
                    if (!parseUnsigned(value, 1, 60, parsed)) error = ConfigError::InvalidValue;
                    else staged.game_diagnostics.thresholds.spike_repeats = static_cast<std::uint8_t>(parsed);
                }
            } else if (key == "SustainFrames") {
                if (gd_keys_seen[6]) error = ConfigError::DuplicateKey;
                else {
                    gd_keys_seen[6] = true;
                    std::uint64_t parsed = 0;
                    if (!parseUnsigned(value, 1, 600, parsed)) error = ConfigError::InvalidValue;
                    else staged.game_diagnostics.thresholds.sustain_frames = static_cast<std::uint16_t>(parsed);
                }
            } else if (key == "WarmupFrames") {
                if (gd_keys_seen[7]) error = ConfigError::DuplicateKey;
                else {
                    gd_keys_seen[7] = true;
                    std::uint64_t parsed = 0;
                    if (!parseUnsigned(value, 0, 3600, parsed)) error = ConfigError::InvalidValue;
                    else staged.game_diagnostics.thresholds.warmup_frames = static_cast<std::uint16_t>(parsed);
                }
            } else if (key == "MaxIncidents") {
                if (gd_keys_seen[8]) error = ConfigError::DuplicateKey;
                else {
                    gd_keys_seen[8] = true;
                    std::uint64_t parsed = 0;
                    if (!parseUnsigned(value, 1, 16, parsed)) error = ConfigError::InvalidValue;
                    else staged.game_diagnostics.thresholds.max_incidents = static_cast<std::uint8_t>(parsed);
                }
            } else if (key == "CooldownSeconds") {
                if (gd_keys_seen[9]) error = ConfigError::DuplicateKey;
                else {
                    gd_keys_seen[9] = true;
                    double parsed = 0.0;
                    if (!parseFloating(value, parsed) || parsed < 0.0 || parsed > 120.0) error = ConfigError::InvalidValue;
                    else staged.game_diagnostics.thresholds.cooldown_us =
                        static_cast<std::uint64_t>(parsed * 1000000.0);
                }
            } else if (key == "PreWindowSeconds") {
                if (gd_keys_seen[10]) error = ConfigError::DuplicateKey;
                else {
                    gd_keys_seen[10] = true;
                    double parsed = 0.0;
                    if (!parseFloating(value, parsed) || parsed < 0.0 || parsed > 60.0) error = ConfigError::InvalidValue;
                    else staged.game_diagnostics.thresholds.pre_window_us =
                        static_cast<std::uint64_t>(parsed * 1000000.0);
                }
            } else if (key == "PostWindowSeconds") {
                if (gd_keys_seen[11]) error = ConfigError::DuplicateKey;
                else {
                    gd_keys_seen[11] = true;
                    double parsed = 0.0;
                    if (!parseFloating(value, parsed) || parsed < 0.0 || parsed > 60.0) error = ConfigError::InvalidValue;
                    else staged.game_diagnostics.thresholds.post_window_us =
                        static_cast<std::uint64_t>(parsed * 1000000.0);
                }
            } else if (key == "MaxLogKiB") {
                if (gd_keys_seen[12]) error = ConfigError::DuplicateKey;
                else {
                    gd_keys_seen[12] = true;
                    std::uint64_t parsed = 0;
                    if (!parseUnsigned(value, 1, 1024 * 1024, parsed)) error = ConfigError::InvalidValue;
                    else staged.game_diagnostics.log.max_bytes = parsed * 1024ull;
                }
            } else if (key == "RotateFiles") {
                if (gd_keys_seen[13]) error = ConfigError::DuplicateKey;
                else {
                    gd_keys_seen[13] = true;
                    std::uint64_t parsed = 0;
                    if (!parseUnsigned(value, 0, 8, parsed)) error = ConfigError::InvalidValue;
                    else staged.game_diagnostics.log.rotate_files = static_cast<std::uint32_t>(parsed);
                }
            } else {
                error = ConfigError::UnknownKey;
            }
        } else if (section == Section::HostBuild) {
            hb_section_used = true;
            hb_line = lineNumber;
            if (key == "ProfileId") {
                if (hb_keys_seen[0]) error = ConfigError::DuplicateKey;
                else {
                    hb_keys_seen[0] = true;
                    std::uint64_t parsed = 0;
                    if (!parseUnsigned(value, 1, 0x7FFFFFFFull, parsed)) error = ConfigError::InvalidValue;
                    else staged.host_build.profile_id = static_cast<std::uint32_t>(parsed);
                }
            } else if (key == "ExpectedSha256") {
                if (hb_keys_seen[1]) error = ConfigError::DuplicateKey;
                else if (!parseSha256(value, staged.host_build.expected_sha256)) error = ConfigError::InvalidValue;
                else hb_keys_seen[1] = true;
            } else {
                error = ConfigError::UnknownKey;
            }
        } else if (key != "FrameTimeWindow") {
            error = ConfigError::UnknownKey;
        } else if (frameTimeWindowSeen) {
            error = ConfigError::DuplicateKey;
        } else {
            std::size_t parsedValue = 0;
            const auto conversion = std::from_chars(
                value.data(), value.data() + value.size(), parsedValue);
            if (conversion.ec != std::errc{} ||
                conversion.ptr != value.data() + value.size() ||
                parsedValue < 30 || parsedValue > 3600) {
                error = ConfigError::InvalidValue;
            } else {
                staged.frame_time_window = parsedValue;
                frameTimeWindowSeen = true;
            }
        }

        if (error != ConfigError::None) {
            result.error = error;
            result.line = lineNumber;
            return result;
        }
    }

    if (!schemaVersionSeen) {
        result.error = ConfigError::MissingSchemaVersion;
        return result;
    }

    // A section is validated as a whole against the module that consumes it, so
    // the INI cannot describe settings the runtime would refuse.
    if (const auto budget = planStreamingBudget(staged.streaming); !budget.ok()) {
        result.error = ConfigError::InvalidValue;
        result.line = streamingLine;
        return result;
    }
    if (StreamingScheduler scheduler;
        !scheduler.configure(staged.stream_scheduler)) {
        result.error = ConfigError::InvalidValue;
        result.line = streamingLine;
        return result;
    }
    if (FramePacer pacer;
        !pacer.configure(FramePacingConfig{staged.frame_rate.reference_fps,
                                           staged.frame_rate.pacing_spin_ms,
                                           staged.frame_rate.pacing_correction_ms})) {
        result.error = ConfigError::InvalidValue;
        result.line = lineNumber;
        return result;
    }
    if (limitsSectionUsed) {
        CapacityLimit limit;
        if (!limit.configure(staged.limits.original_capacity,
                             staged.limits.element_size_bytes) ||
            staged.limits.requested_capacity < staged.limits.original_capacity) {
            result.error = ConfigError::InvalidValue;
            result.line = limitsLine;
            return result;
        }
    }

    if (gd_section_used) {
        if (!validDiagnosticsConfig(staged.game_diagnostics.thresholds) ||
            !validLogConfig(staged.game_diagnostics.log)) {
            result.error = ConfigError::InvalidValue;
            result.line = gd_line;
            return result;
        }
    }

    // Host accreditation is only meaningful as a complete pair: a profile id
    // without a digest (or the reverse) would look accredited to no reader.
    if (hb_section_used) {
        if (!hb_keys_seen[0] || !hb_keys_seen[1]) {
            result.error = ConfigError::InvalidValue;
            result.line = hb_line;
            return result;
        }
        staged.host_build.configured = true;
    }
    // Validate even when the section is absent but the module is enabled by
    // default flags? The defaults are valid, so only check if explicitly used.

    result.config = staged;
    return result;
}

std::string_view configErrorMessage(ConfigError error) noexcept {
    switch (error) {
    case ConfigError::None: return "configuration is valid";
    case ConfigError::InputTooLarge: return "input exceeds configured limit";
    case ConfigError::LineTooLong: return "line exceeds configured limit";
    case ConfigError::EmbeddedNull: return "input contains a null byte";
    case ConfigError::InvalidSection: return "section is invalid";
    case ConfigError::InvalidEntry: return "entry is invalid";
    case ConfigError::UnknownKey: return "key is not recognized";
    case ConfigError::DuplicateKey: return "key is duplicated";
    case ConfigError::InvalidValue: return "value is invalid";
    case ConfigError::MissingSchemaVersion: return "schema version is required";
    case ConfigError::UnsupportedSchemaVersion: return "schema version is unsupported";
    }
    return "configuration error";
}

} // namespace vcp

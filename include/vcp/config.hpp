#pragma once

#include <array>
#include <cstddef>
#include <string_view>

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
    Count,
};

struct Config {
    std::array<ModuleMode, static_cast<std::size_t>(ModuleId::Count)> modules{
        ModuleMode::Diagnostic,
        ModuleMode::Disabled,
        ModuleMode::Disabled,
        ModuleMode::Disabled,
        ModuleMode::Disabled,
    };
    std::size_t frame_time_window{300};

    ModuleMode mode(ModuleId module) const noexcept;
};

enum class ConfigError {
    None,
    InputTooLarge,
    LineTooLong,
    InvalidSection,
    InvalidEntry,
    UnknownKey,
    DuplicateKey,
    InvalidValue,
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

} // namespace vcp

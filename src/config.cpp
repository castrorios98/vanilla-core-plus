#include "vcp/config.hpp"

#include <charconv>

namespace vcp {
namespace {

constexpr std::size_t kMaxInputBytes = 16 * 1024;
constexpr std::size_t kMaxLineBytes = 256;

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
    if (text.size() > kMaxInputBytes) {
        result.error = ConfigError::InputTooLarge;
        return result;
    }

    enum class Section {
        None,
        Modules,
        Diagnostics,
    };

    Section section = Section::None;
    std::array<bool, static_cast<std::size_t>(ModuleId::Count)> moduleKeysSeen{};
    bool frameTimeWindowSeen = false;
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

        line = trim(line);
        if (line.empty() || line.front() == ';' || line.front() == '#') {
            continue;
        }

        if (line.front() == '[' && line.back() == ']') {
            const auto name = trim(line.substr(1, line.size() - 2));
            if (name == "Modules") {
                section = Section::Modules;
            } else if (name == "Diagnostics") {
                section = Section::Diagnostics;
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
        const auto value = trim(line.substr(equals + 1));
        if (key.empty() || value.empty()) {
            result.error = ConfigError::InvalidEntry;
            result.line = lineNumber;
            return result;
        }

        ConfigError error = ConfigError::None;
        if (section == Section::Modules) {
            error = setModule(result.config, key, value, moduleKeysSeen);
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
                result.config.frame_time_window = parsedValue;
                frameTimeWindowSeen = true;
            }
        }

        if (error != ConfigError::None) {
            result.error = error;
            result.line = lineNumber;
            return result;
        }
    }

    return result;
}

} // namespace vcp

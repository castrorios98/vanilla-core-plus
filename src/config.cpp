#include "vcp/config.hpp"

#include <charconv>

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
    };

    if (text.substr(0, kUtf8Bom.size()) == kUtf8Bom) {
        text.remove_prefix(kUtf8Bom.size());
    }

    Section section = Section::None;
    std::array<bool, static_cast<std::size_t>(ModuleId::Count)> moduleKeysSeen{};
    bool frameTimeWindowSeen = false;
    bool schemaVersionSeen = false;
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

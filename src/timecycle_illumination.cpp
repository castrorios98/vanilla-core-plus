#include "vcp/timecycle_illumination.hpp"

#include <cmath>

namespace vcp {
namespace {

bool isSpace(char c) noexcept {
    return c == ' ' || c == '\t' || c == '\v' || c == '\f';
}

std::string_view trim(std::string_view text) noexcept {
    while (!text.empty() && isSpace(text.front())) {
        text.remove_prefix(1);
    }
    while (!text.empty() && (isSpace(text.back()) || text.back() == '\r' ||
                             text.back() == '\n')) {
        text.remove_suffix(1);
    }
    return text;
}

bool isComment(std::string_view trimmed) noexcept {
    return !trimmed.empty() && (trimmed.front() == '#' || trimmed.front() == ';');
}

// Splits `line` into at most `maxColumns` whitespace-separated tokens and
// stores them in `out`. Returns the number of columns written.
std::size_t splitColumns(std::string_view line, std::string_view* out,
                         std::size_t maxColumns) noexcept {
    std::size_t count = 0;
    std::size_t index = 0;
    const std::size_t size = line.size();
    while (index < size && count < maxColumns) {
        while (index < size && isSpace(line[index])) {
            ++index;
        }
        if (index >= size) {
            break;
        }
        const std::size_t start = index;
        while (index < size && !isSpace(line[index])) {
            ++index;
        }
        out[count++] = line.substr(start, index - start);
    }
    return count;
}

bool parseFinite(std::string_view token, double& out) noexcept {
    if (token.empty()) {
        return false;
    }
    // Strict manual parse: optional sign, digits, optional fraction.
    // Rejects anything that is not a plain decimal number so that garbage in
    // the timecycle cannot leak into the lighting state.
    std::size_t index = 0;
    bool anyDigit = false;
    if (token[index] == '+' || token[index] == '-') {
        ++index;
    }
    while (index < token.size() && token[index] >= '0' && token[index] <= '9') {
        ++index;
        anyDigit = true;
    }
    if (index < token.size() && token[index] == '.') {
        ++index;
        while (index < token.size() && token[index] >= '0' && token[index] <= '9') {
            ++index;
            anyDigit = true;
        }
    }
    if (!anyDigit || index != token.size()) {
        return false;
    }
    // token is a validated decimal literal; strtod-style conversion via
    // std::from_chars is unavailable on some toolchains, so parse manually.
    double sign = 1.0;
    std::size_t cursor = 0;
    if (token[cursor] == '+') {
        ++cursor;
    } else if (token[cursor] == '-') {
        sign = -1.0;
        ++cursor;
    }
    double whole = 0.0;
    while (cursor < token.size() && token[cursor] >= '0' && token[cursor] <= '9') {
        whole = whole * 10.0 + static_cast<double>(token[cursor] - '0');
        ++cursor;
    }
    double fraction = 0.0;
    double scale = 0.1;
    if (cursor < token.size() && token[cursor] == '.') {
        ++cursor;
        while (cursor < token.size() && token[cursor] >= '0' && token[cursor] <= '9') {
            fraction += static_cast<double>(token[cursor] - '0') * scale;
            scale *= 0.1;
            ++cursor;
        }
    }
    const double value = sign * (whole + fraction);
    if (!std::isfinite(value)) {
        return false;
    }
    out = value;
    return true;
}

} // namespace

TimecycleIllumination resolveIllumination(std::string_view line) noexcept {
    TimecycleIllumination result{};

    const std::string_view trimmed = trim(line);
    if (trimmed.empty() || isComment(trimmed)) {
        return result; // not a data line, no value
    }
    result.is_data_line = true;

    std::string_view columns[kIlluminationColumn + 2];
    const std::size_t count =
        splitColumns(trimmed, columns, kIlluminationColumn + 2);

    if (count > kIlluminationColumn) {
        double parsed = 0.0;
        if (parseFinite(columns[kIlluminationColumn], parsed)) {
            result.value = parsed;
            result.explicit_value = true;
            return result;
        }
    }
    // Documented SilentPatch behavior: an absent (or unusable) illumination
    // value defaults to 1.0 instead of leaving the slot uninitialized.
    result.value = kTimecycleIlluminationDefault;
    result.explicit_value = false;
    return result;
}

TimecycleDocumentIllumination resolveIlluminationDocument(
    std::string_view document) noexcept {
    TimecycleDocumentIllumination result{};
    std::size_t start = 0;
    while (start <= document.size()) {
        std::size_t end = document.find('\n', start);
        if (end == std::string_view::npos) {
            end = document.size();
        }
        const auto line = resolveIllumination(document.substr(start, end - start));
        if (line.is_data_line) {
            result.value = line.value;
            result.explicit_value = line.explicit_value;
            result.has_value = true;
            ++result.data_lines;
        }
        if (end == document.size()) {
            break;
        }
        start = end + 1;
    }
    return result;
}

} // namespace vcp

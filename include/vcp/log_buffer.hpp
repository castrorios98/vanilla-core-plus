#pragma once

#include <array>
#include <cstddef>
#include <mutex>
#include <string_view>

namespace vcp {

enum class LogLevel {
    Info,
    Warning,
    Error,
};

struct LogEntry {
    LogLevel level{LogLevel::Info};
    std::array<char, 160> message{};
};

struct LogSnapshot {
    std::array<LogEntry, 128> entries{};
    std::size_t count{0};
};

class BoundedLog {
public:
    static constexpr std::size_t kCapacity = 128;
    static constexpr std::size_t kMessageCapacity = 160;

    void push(LogLevel level, std::string_view message) noexcept;
    LogSnapshot snapshot() const noexcept;

private:
    mutable std::mutex mutex_{};
    std::array<LogEntry, kCapacity> entries_{};
    std::size_t next_{0};
    std::size_t count_{0};
};

} // namespace vcp

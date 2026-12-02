#include "vcp/log_buffer.hpp"

#include <algorithm>
#include <cstring>

namespace vcp {

void BoundedLog::push(LogLevel level, std::string_view message) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    auto& entry = entries_[next_];
    entry.level = level;
    entry.message.fill('\0');
    const auto copySize = std::min(message.size(), kMessageCapacity - 1);
    if (copySize > 0) {
        std::memcpy(entry.message.data(), message.data(), copySize);
    }
    next_ = (next_ + 1) % kCapacity;
    if (count_ < kCapacity) {
        ++count_;
    }
}

LogSnapshot BoundedLog::snapshot() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    LogSnapshot result{};
    result.count = count_;
    const auto oldest = (next_ + kCapacity - count_) % kCapacity;
    for (std::size_t index = 0; index < count_; ++index) {
        result.entries[index] = entries_[(oldest + index) % kCapacity];
    }
    return result;
}

} // namespace vcp

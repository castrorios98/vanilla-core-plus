#include "vcp/frame_time_window.hpp"

#include <algorithm>
#include <cmath>

namespace vcp {
namespace {

std::size_t percentileIndex(double percentile, std::size_t count) noexcept {
    const auto rank = static_cast<std::size_t>(std::ceil(percentile * count));
    return rank == 0 ? 0 : rank - 1;
}

} // namespace

bool FrameTimeWindow::configure(std::size_t capacity) noexcept {
    if (capacity < 30 || capacity > kCapacity) return false;
    if (capacity != capacity_) {
        capacity_ = capacity;
        clear();
    }
    return true;
}

bool FrameTimeWindow::record(double milliseconds) noexcept {
    if (!std::isfinite(milliseconds) || milliseconds <= 0.0) {
        return false;
    }
    samples_[next_] = milliseconds;
    next_ = (next_ + 1) % capacity_;
    if (count_ < capacity_) {
        ++count_;
    }
    return true;
}

FrameTimeStats FrameTimeWindow::snapshot() const noexcept {
    FrameTimeStats stats{};
    stats.sample_count = count_;
    if (count_ == 0) {
        return stats;
    }

    auto sorted = samples_;
    std::sort(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(count_));
    stats.median_ms = sorted[percentileIndex(0.50, count_)];
    stats.p95_ms = sorted[percentileIndex(0.95, count_)];
    stats.p99_ms = sorted[percentileIndex(0.99, count_)];

    for (std::size_t index = 0; index < count_; ++index) {
        const auto sample = samples_[index];
        stats.over_33_333_ms += sample > (1000.0 / 30.0) ? 1U : 0U;
        stats.over_50_ms += sample > 50.0 ? 1U : 0U;
        stats.over_100_ms += sample > 100.0 ? 1U : 0U;
    }
    return stats;
}

void FrameTimeWindow::clear() noexcept {
    next_ = 0;
    count_ = 0;
}

} // namespace vcp

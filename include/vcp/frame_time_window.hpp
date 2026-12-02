#pragma once

#include <array>
#include <cstddef>

namespace vcp {

struct FrameTimeStats {
    std::size_t sample_count{0};
    double median_ms{0.0};
    double p95_ms{0.0};
    double p99_ms{0.0};
    std::size_t over_33_333_ms{0};
    std::size_t over_50_ms{0};
    std::size_t over_100_ms{0};
};

class FrameTimeWindow {
public:
    static constexpr std::size_t kCapacity = 3600;

    // Configure only when changing settings, on the same thread as record/snapshot.
    // Reject invalid sizes without changing existing samples. Valid changes clear history.
    bool configure(std::size_t capacity) noexcept;
    std::size_t capacity() const noexcept { return capacity_; }
    bool record(double milliseconds) noexcept;
    FrameTimeStats snapshot() const noexcept;
    void clear() noexcept;

private:
    std::array<double, kCapacity> samples_{};
    std::size_t capacity_{300};
    std::size_t next_{0};
    std::size_t count_{0};
};

} // namespace vcp

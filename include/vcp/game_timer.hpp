#pragma once

#include <cstdint>

namespace vcp {

// FIX-001 — independent implementation of a documented SilentPatch behavior.
//
// Reference (research only, no code copied):
// CookiePLMonster/SilentPatch, MIT License, CHANGELOG-SA.md:
// "Game timers now tick more accurately, making them not freeze if the
// framerate exceeds 1000 frames per second; in other words, this fixes
// occasional freezes on fadeouts if playing with the Frame Limiter off."
// The project is MIT since 2024-10-25; this module contains no upstream code,
// no game address, no signature and no hook. Nothing here is called by the ASI.

enum class GameClockStatus : std::uint8_t {
    Ok = 0,
    NotFinite,
    Negative,
    // The documented defect is a counter that stops advancing. Saturation is
    // the opposite failure: the clock never rewinds and never wraps.
    Saturated,
};

// Exact ceiling for the accumulated whole milliseconds, kept below 2^53 so
// whole + remainder stays exactly representable as a double.
inline constexpr std::uint64_t kGameClockMaxWholeMs = std::uint64_t{1} << 52;

// Millisecond clock that keeps the sub-millisecond remainder between frames.
// The vanilla counter adds a truncated whole-millisecond delta, so above
// 1000 FPS every frame contributes zero and the clock freezes. Keeping the
// remainder makes the total depend only on elapsed time, not on frame count.
class GameClock {
public:
    // Adds one frame's contribution in milliseconds. A rejected sample leaves
    // the state untouched, so a corrupt sample cannot rewind the clock.
    GameClockStatus advance(double frame_ms) noexcept;

    void reset() noexcept;

    std::uint64_t whole_ms() const noexcept { return whole_ms_; }

    // Whole milliseconds plus the sub-millisecond remainder.
    double total_ms() const noexcept;

    // Writes the number of complete `period_ms` periods into `out` and returns
    // false for a non-finite or non-positive period (no write in that case).
    bool completedPeriods(double period_ms, std::uint64_t& out) const noexcept;

    std::uint64_t frames() const noexcept { return frames_; }
    bool saturated() const noexcept { return saturated_; }

private:
    std::uint64_t whole_ms_{0};
    double remainder_ms_{0.0};
    std::uint64_t frames_{0};
    bool saturated_{false};
};

} // namespace vcp

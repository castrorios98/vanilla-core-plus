#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "vcp/game_diagnostics.hpp"

namespace vcp {

// FREEBUFF-CORE-048 — source contract.
//
// CORE-047 accepts measurements from its caller and never reads the game. This
// header names the measurement groups and records, per session, whether a group
// has an accredited source. It contains no game address: a future native
// adapter supplies values that were verified elsewhere (see
// docs/FREEBUFF-CORE-048.md, section 3). When a group is Unavailable the
// recorder stays silent for it and counts the frames as unknown.

enum class MetricSource : std::uint8_t {
    FrameTime = 0,
    Streaming,
    Memory,
    Limits,
    IoWait,
    Lights,
    Content,
    Count,
};

// - Unavailable: no verified source. No incident is possible for the group.
// - ReadOnly: the caller reads published counters and supplies them.
// - Cooperative: another loaded module supplies its own counters.
enum class SourceState : std::uint8_t {
    Unavailable = 0,
    ReadOnly,
    Cooperative,
};

const char* metricSourceName(MetricSource source) noexcept;
const char* sourceStateName(SourceState state) noexcept;

struct SourceAvailability {
    std::array<SourceState, static_cast<std::size_t>(MetricSource::Count)> states{};

    void set(MetricSource source, SourceState state) noexcept;
    SourceState get(MetricSource source) const noexcept;
};

// Read-only view of the streaming budget. The values come from a source
// verified in the documentation; this layer only converts them. No address and
// no offset is compiled here.
struct StreamingView {
    bool valid{false};
    std::uint32_t memory_available_bytes{0};
    std::uint32_t memory_used_bytes{0};
};

// Builds a frame observation from the view. Only the memory group is filled:
// the queue depth has no verified semantic, so it stays not observable.
FrameObservation makeStreamingObservation(const StreamingView& view, double frame_ms,
                                          std::uint64_t now_us) noexcept;

// Bounded text report of the source table, for the log header. Returns the
// length the complete text needs, like snprintf.
std::size_t writeSourceReport(const SourceAvailability& sources, char* out,
                              std::size_t capacity) noexcept;

} // namespace vcp

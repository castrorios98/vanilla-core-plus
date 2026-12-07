#pragma once

#include <cstddef>
#include <cstdint>

namespace vcp {

// STREAM-001 — bounded streaming work with preload, priority and memory pressure.
//
// Research reference only (no code copied): Proper Streaming (Junior_Djjr /
// MixMods, v1.1) is a closed-source ASI with no published licence. Its public
// description claims LOD preloading to avoid blue holes, fewer disk reads and
// stutters, and automatic unloading of assets that are no longer needed when
// nearing the streaming or process memory limit. This module implements those
// mechanisms independently; it makes no claim of parity with that mod.
//
// The scheduler never touches the disk or the game: the caller enqueues known
// resource ids, pulls a bounded amount of work per frame, and reports loads.
// All state is fixed-size; no allocation, no threading.

struct StreamingSchedulerConfig {
    // Hard cap of requests started per frame. HDD-friendly: small bursts keep
    // frame time stable instead of one large stall.
    std::uint16_t requests_per_frame{4};
    // Wall-clock budget per frame for request dispatch, in microseconds.
    std::uint32_t frame_budget_us{2000};
    // Evict until the working set is at most this percentage of the budget.
    std::uint8_t evict_below_percent{75};
};

struct StreamingRequest {
    std::uint32_t id{0};
    // Distance to the camera in centimetres; smaller is more urgent.
    std::uint32_t distance_cm{0};
    std::uint64_t bytes{0};
};

struct StreamingStats {
    std::uint64_t enqueued{0};
    std::uint64_t duplicates{0};
    std::uint64_t cancelled{0};
    std::uint64_t processed{0};
    std::uint64_t queue_full{0};
    std::uint64_t evicted{0};
    std::uint64_t bytes_evicted{0};
    std::uint64_t frames{0};
    // Frames that ended with work left because the caps were reached.
    std::uint64_t capped_frames{0};
    std::uint64_t resident_full{0};
};

class StreamingScheduler {
public:
    static constexpr std::size_t kQueueCapacity = 256;
    static constexpr std::size_t kResidentCapacity = 256;

    // Rejects zero or out-of-range caps instead of clamping them.
    bool configure(const StreamingSchedulerConfig& config) noexcept;
    bool configured() const noexcept { return configured_; }
    const StreamingSchedulerConfig& config() const noexcept { return config_; }

    // Rejects a duplicate id (queued or resident) and a full queue.
    bool enqueue(const StreamingRequest& request) noexcept;
    // Removes a queued request; false when it was not queued.
    bool cancel(std::uint32_t id) noexcept;

    // Starts a frame window at a monotonic timestamp in microseconds.
    void beginFrame(std::uint64_t now_us) noexcept;

    // Returns the nearest queued request within the per-frame caps. False when
    // the queue is empty, the cap is reached or the time budget is spent.
    bool next(std::uint64_t now_us, StreamingRequest& out) noexcept;

    // Marks a resource resident. An already resident id updates its distance and
    // size (delta accounting); a queued id is removed from the queue.
    // An unrepresentable working set leaves residency and the queue intact.
    bool noteLoaded(std::uint32_t id, std::uint32_t distance_cm,
                    std::uint64_t bytes, bool pinned) noexcept;
    bool noteUnloaded(std::uint32_t id) noexcept;

    // Evicts the farthest non-pinned residents until the working set is at most
    // `budget_bytes * evict_below_percent / 100`. Emits the victims; returns how
    // many were written. Immediate accounting: the working set shrinks as the
    // victims are emitted, so the caller frees them.
    std::size_t evictToBudget(std::uint64_t budget_bytes, StreamingRequest* out,
                              std::size_t out_capacity) noexcept;

    std::size_t queued() const noexcept { return queued_; }
    std::uint64_t workingSetBytes() const noexcept { return working_set_bytes_; }
    bool isResident(std::uint32_t id) const noexcept;
    bool isPinned(std::uint32_t id) const noexcept;
    const StreamingStats& stats() const noexcept { return stats_; }

private:
    struct QueueEntry {
        StreamingRequest request{};
        bool used{false};
    };
    struct ResidentEntry {
        std::uint32_t id{0};
        std::uint32_t distance_cm{0};
        std::uint64_t bytes{0};
        bool pinned{false};
        bool used{false};
    };

    std::size_t findQueued(std::uint32_t id) const noexcept;
    std::size_t findResident(std::uint32_t id) const noexcept;
    bool removeQueued(std::size_t index) noexcept;

    StreamingSchedulerConfig config_{};
    bool configured_{false};
    QueueEntry queue_[kQueueCapacity]{};
    ResidentEntry resident_[kResidentCapacity]{};
    std::size_t queued_{0};
    std::uint64_t working_set_bytes_{0};
    std::uint64_t frame_start_us_{0};
    std::uint16_t dispatched_{0};
    bool frame_started_{false};
    bool cap_counted_{false};
    StreamingStats stats_{};
};

} // namespace vcp

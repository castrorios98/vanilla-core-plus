#include "vcp/streaming_scheduler.hpp"

#include <limits>

namespace vcp {
namespace {

constexpr std::size_t kNotFound = static_cast<std::size_t>(-1);
constexpr auto kMaxBytes = (std::numeric_limits<std::uint64_t>::max)();

bool validConfig(const StreamingSchedulerConfig& config) noexcept {
    return config.requests_per_frame >= 1 && config.requests_per_frame <= 32 &&
           config.frame_budget_us >= 100 && config.frame_budget_us <= 20000 &&
           config.evict_below_percent >= 50 && config.evict_below_percent <= 95;
}

} // namespace

bool StreamingScheduler::configure(const StreamingSchedulerConfig& config) noexcept {
    if (!validConfig(config)) {
        return false;
    }
    config_ = config;
    for (auto& entry : queue_) {
        entry = QueueEntry{};
    }
    for (auto& entry : resident_) {
        entry = ResidentEntry{};
    }
    queued_ = 0;
    working_set_bytes_ = 0;
    frame_start_us_ = 0;
    dispatched_ = 0;
    frame_started_ = false;
    cap_counted_ = false;
    stats_ = StreamingStats{};
    configured_ = true;
    return true;
}

std::size_t StreamingScheduler::findQueued(std::uint32_t id) const noexcept {
    for (std::size_t i = 0; i < kQueueCapacity; ++i) {
        if (queue_[i].used && queue_[i].request.id == id) {
            return i;
        }
    }
    return kNotFound;
}

std::size_t StreamingScheduler::findResident(std::uint32_t id) const noexcept {
    for (std::size_t i = 0; i < kResidentCapacity; ++i) {
        if (resident_[i].used && resident_[i].id == id) {
            return i;
        }
    }
    return kNotFound;
}

bool StreamingScheduler::removeQueued(std::size_t index) noexcept {
    if (index >= kQueueCapacity || !queue_[index].used) {
        return false;
    }
    queue_[index] = QueueEntry{};
    --queued_;
    return true;
}

bool StreamingScheduler::enqueue(const StreamingRequest& request) noexcept {
    if (!configured_) {
        return false;
    }
    if (findQueued(request.id) != kNotFound || findResident(request.id) != kNotFound) {
        ++stats_.duplicates;
        return false;
    }
    if (queued_ >= kQueueCapacity) {
        ++stats_.queue_full;
        return false;
    }
    for (auto& entry : queue_) {
        if (!entry.used) {
            entry.used = true;
            entry.request = request;
            ++queued_;
            ++stats_.enqueued;
            return true;
        }
    }
    return false; // unreachable with consistent accounting
}

bool StreamingScheduler::cancel(std::uint32_t id) noexcept {
    const auto index = findQueued(id);
    if (!removeQueued(index)) {
        return false;
    }
    ++stats_.cancelled;
    return true;
}

void StreamingScheduler::beginFrame(std::uint64_t now_us) noexcept {
    frame_start_us_ = now_us;
    dispatched_ = 0;
    frame_started_ = true;
    cap_counted_ = false;
    ++stats_.frames;
}

bool StreamingScheduler::next(std::uint64_t now_us, StreamingRequest& out) noexcept {
    if (!configured_ || !frame_started_ || queued_ == 0) {
        return false;
    }
    // A non-monotonic timestamp is a faulty sample: stop this frame rather than
    // giving the budget a negative reading.
    if (now_us < frame_start_us_) {
        return false;
    }
    const bool capped = dispatched_ >= config_.requests_per_frame ||
                        now_us - frame_start_us_ >= config_.frame_budget_us;
    if (capped) {
        if (!cap_counted_) {
            ++stats_.capped_frames;
            cap_counted_ = true;
        }
        return false;
    }

    std::size_t best = kNotFound;
    for (std::size_t i = 0; i < kQueueCapacity; ++i) {
        if (!queue_[i].used) {
            continue;
        }
        if (best == kNotFound) {
            best = i;
            continue;
        }
        const auto& candidate = queue_[i].request;
        const auto& current = queue_[best].request;
        if (candidate.distance_cm < current.distance_cm ||
            (candidate.distance_cm == current.distance_cm && candidate.id < current.id)) {
            best = i;
        }
    }
    if (best == kNotFound) {
        return false;
    }

    out = queue_[best].request;
    queue_[best] = QueueEntry{};
    --queued_;
    ++dispatched_;
    ++stats_.processed;
    return true;
}

bool StreamingScheduler::noteLoaded(std::uint32_t id, std::uint32_t distance_cm,
                                   std::uint64_t bytes, bool pinned) noexcept {
    if (!configured_) {
        return false;
    }
    const auto existing = findResident(id);
    if (existing != kNotFound) {
        auto& entry = resident_[existing];
        const auto other_bytes = working_set_bytes_ - entry.bytes;
        if (bytes > kMaxBytes - other_bytes) return false;
        working_set_bytes_ = other_bytes + bytes;
        entry.bytes = bytes;
        entry.distance_cm = distance_cm;
        entry.pinned = pinned;
    } else {
        std::size_t free = kNotFound;
        for (std::size_t i = 0; i < kResidentCapacity; ++i) {
            if (!resident_[i].used) {
                free = i;
                break;
            }
        }
        if (free == kNotFound) {
            ++stats_.resident_full;
            return false;
        }
        if (bytes > kMaxBytes - working_set_bytes_) return false;
        resident_[free].used = true;
        resident_[free].id = id;
        resident_[free].distance_cm = distance_cm;
        resident_[free].bytes = bytes;
        resident_[free].pinned = pinned;
        working_set_bytes_ += bytes;
    }
    // A resource that just became resident must not stay queued.
    removeQueued(findQueued(id));
    return true;
}

bool StreamingScheduler::noteUnloaded(std::uint32_t id) noexcept {
    const auto index = findResident(id);
    if (index == kNotFound) {
        return false;
    }
    if (resident_[index].bytes <= working_set_bytes_) {
        working_set_bytes_ -= resident_[index].bytes;
    } else {
        working_set_bytes_ = 0;
    }
    resident_[index] = ResidentEntry{};
    return true;
}

std::size_t StreamingScheduler::evictToBudget(std::uint64_t budget_bytes,
                                             StreamingRequest* out,
                                             std::size_t out_capacity) noexcept {
    if (!configured_ || out == nullptr || out_capacity == 0) {
        return 0;
    }
    // Percent of the budget, computed without overflowing the multiplication.
    const std::uint64_t target =
        (budget_bytes / 100u) * config_.evict_below_percent +
        ((budget_bytes % 100u) * config_.evict_below_percent) / 100u;

    std::size_t emitted = 0;
    while (working_set_bytes_ > target && emitted < out_capacity) {
        std::size_t victim = kNotFound;
        for (std::size_t i = 0; i < kResidentCapacity; ++i) {
            const auto& entry = resident_[i];
            if (!entry.used || entry.pinned) {
                continue;
            }
            if (victim == kNotFound ||
                entry.distance_cm > resident_[victim].distance_cm ||
                (entry.distance_cm == resident_[victim].distance_cm &&
                 entry.id > resident_[victim].id)) {
                victim = i;
            }
        }
        if (victim == kNotFound) {
            break; // everything left is pinned
        }
        out[emitted] = StreamingRequest{resident_[victim].id,
                                        resident_[victim].distance_cm,
                                        resident_[victim].bytes};
        working_set_bytes_ -= resident_[victim].bytes;
        resident_[victim] = ResidentEntry{};
        ++emitted;
        ++stats_.evicted;
        const auto bytes = out[emitted - 1].bytes;
        stats_.bytes_evicted = bytes > kMaxBytes - stats_.bytes_evicted
            ? kMaxBytes : stats_.bytes_evicted + bytes;
    }
    return emitted;
}

bool StreamingScheduler::isResident(std::uint32_t id) const noexcept {
    return findResident(id) != kNotFound;
}

bool StreamingScheduler::isPinned(std::uint32_t id) const noexcept {
    const auto index = findResident(id);
    return index != kNotFound && resident_[index].pinned;
}

} // namespace vcp

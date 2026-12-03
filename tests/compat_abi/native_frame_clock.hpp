#pragma once

#include "traffic_frame_adapter.hpp"

namespace vcp::compat::abi {

enum class FrameStatus { Accepted, Duplicate, NotReady, NeedsBoundary, Exhausted };

struct FrameObservation {
    FrameStatus status;
    TrafficFrame frame{};
};

// The single owner-thread post-Process callback supplies one read of the
// native counter. Only verified startup/lifecycle notifications may rearm
// the clock. Rendering, timers and callbacks in other modules do not drive it.
class NativeFrameClock final {
public:
    void notifyBoundary() noexcept {
        if (state_ != State::Exhausted) state_ = State::AwaitingWorld;
    }

    FrameObservation postProcess(uint32_t counter, bool worldReady) noexcept {
        if (state_ == State::Exhausted) return {FrameStatus::Exhausted};
        if (!worldReady) {
            if (state_ == State::Active) state_ = State::NeedsBoundary;
            return {FrameStatus::NotReady};
        }
        if (state_ == State::NeedsBoundary) return {FrameStatus::NeedsBoundary};
        if (state_ == State::AwaitingWorld) {
            if (world_ == UINT64_MAX) return exhaust();
            ++world_;
            sequence_ = 0;
            state_ = State::Active;
        } else {
            const uint32_t delta = counter - lastCounter_;
            if (!delta) return {FrameStatus::Duplicate};
            if (delta >= (uint32_t{1} << 31)) {
                state_ = State::NeedsBoundary;
                return {FrameStatus::NeedsBoundary};
            }
        }
        if (sequence_ == UINT64_MAX) return exhaust();
        lastCounter_ = counter;
        return {FrameStatus::Accepted, {world_, ++sequence_}};
    }

private:
    enum class State { NeedsBoundary, AwaitingWorld, Active, Exhausted };

    FrameObservation exhaust() noexcept {
        state_ = State::Exhausted;
        return {FrameStatus::Exhausted};
    }

    State state_ = State::NeedsBoundary;
    uint32_t lastCounter_{};
    uint64_t world_{};
    uint64_t sequence_{};
};

} // namespace vcp::compat::abi

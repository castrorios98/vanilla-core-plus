#pragma once

#include "private_abi.h"

#include <thread>

// Fixture for one existing Traffic dispatcher. It discovers Core optionally
// and selects one sampling path per post-process invocation.
class TrafficPath final {
public:
    using Sample = void (*)(void*, uint64_t) noexcept;

    TrafficPath(Sample sampler, void* data) noexcept : sample_(sampler), data_(data) {}
    TrafficPath(const TrafficPath&) = delete;
    TrafficPath& operator=(const TrafficPath&) = delete;

    VcpAbiResult connect(VcpCoopQueryFn query, const VcpCoopGrant& grant) noexcept {
        if (auto code = guard(); code != VCP_ABI_OK) return code;
        if (state_ != State::Autonomous) return VCP_ABI_BUSY;
        if (!query) return VCP_ABI_ABSENT;
        VcpCoopApi api{};
        if (auto code = query(VCP_COOP_MAJOR, VCP_COOP_MINOR, &api, sizeof(api)); code != VCP_ABI_OK) {
            return code;
        }
        if (api.struct_size != sizeof(api) || api.major != VCP_COOP_MAJOR ||
            api.minor != VCP_COOP_MINOR || api.reserved || !api.link || !api.observe ||
            !api.restart_notice || !api.world_usable || !api.tick || !api.revoke || !api.detach) {
            return VCP_ABI_VERSION;
        }
        VcpCoopLease lease{};
        const VcpCoopLink request{sizeof(VcpCoopLink), 0, grant, consume, this};
        const auto code = api.link(&request, sizeof(request), &lease, sizeof(lease));
        if (code == VCP_ABI_OK) {
            api_ = api;
            lease_ = lease;
            state_ = State::Linked;
        }
        return code;
    }

    VcpAbiResult post_process(uint64_t frame) noexcept {
        if (auto code = guard(); code != VCP_ABI_OK) return code;
        if (!frame || frame == UINT64_MAX) return VCP_ABI_INVALID;
        if (state_ == State::Draining || frame < last_) return VCP_ABI_STALE;
        if (frame == last_) return VCP_ABI_DUPLICATE;
        if (state_ == State::Autonomous) {
            sample_once(frame);
            return VCP_ABI_OK;
        }
        pending_ = frame;
        const auto code = api_.tick(lease_, frame);
        pending_ = 0;
        return code;
    }

    VcpAbiResult observe(uint64_t profile, uint64_t revision, uint64_t chain) noexcept {
        if (auto code = guard(); code != VCP_ABI_OK) return code;
        if (state_ != State::Linked) return VCP_ABI_ABSENT;
        const auto code = api_.observe(lease_, profile, revision, chain);
        if (code == VCP_ABI_REJECTED) state_ = State::Draining;
        return code;
    }

    VcpAbiResult world_usable() noexcept {
        if (auto code = guard(); code != VCP_ABI_OK) return code;
        return state_ == State::Linked ? api_.world_usable(lease_) : VCP_ABI_ABSENT;
    }

    VcpAbiResult restart_notice() noexcept {
        if (auto code = guard(); code != VCP_ABI_OK) return code;
        return state_ == State::Linked ? api_.restart_notice(lease_) : VCP_ABI_ABSENT;
    }

    VcpAbiResult start_retirement() noexcept {
        if (auto code = guard(); code != VCP_ABI_OK) return code;
        if (state_ == State::Autonomous) return VCP_ABI_ABSENT;
        const auto code = api_.revoke(lease_);
        if (code == VCP_ABI_OK) state_ = State::Draining;
        return code;
    }

    VcpAbiResult finish_retirement() noexcept {
        if (auto code = guard(); code != VCP_ABI_OK) return code;
        if (state_ != State::Draining) return VCP_ABI_BUSY;
        const auto code = api_.detach(lease_);
        if (code == VCP_ABI_OK) {
            api_ = {};
            lease_ = {};
            state_ = State::Autonomous;
        }
        return code;
    }

private:
    enum class State { Autonomous, Linked, Draining };

    VcpAbiResult guard() const noexcept {
        if (std::this_thread::get_id() != owner_) return VCP_ABI_WRONG_THREAD;
        return sampling_ ? VCP_ABI_BUSY : VCP_ABI_OK;
    }

    void sample_once(uint64_t frame) noexcept {
        last_ = frame;
        sampling_ = true;
        sample_(data_, frame);
        sampling_ = false;
    }

    static void VCP_ABI_CALL consume(void* data, const VcpCoopEvent* event) noexcept {
        auto& self = *static_cast<TrafficPath*>(data);
        if (event->struct_size == sizeof(*event) && event->kind == VCP_COOP_TICK &&
            event->generation == self.lease_.generation && event->frame == self.pending_ &&
            event->frame > self.last_) self.sample_once(event->frame);
    }

    const std::thread::id owner_ = std::this_thread::get_id();
    const Sample sample_;
    void* const data_;
    VcpCoopApi api_{};
    VcpCoopLease lease_{};
    uint64_t last_{};
    uint64_t pending_{};
    State state_{State::Autonomous};
    bool sampling_{};
};

#pragma once

#include "vcp/compat_abi.h"

#include <array>
#include <thread>

namespace vcp::compat::abi {

struct TrafficFrame {
    uint64_t world{};
    uint64_t number{};
    bool matches(TrafficFrame other) const noexcept {
        return world == other.world && number == other.number;
    }
};

struct TrafficCoreStamp {
    uint64_t epoch{};
    uint64_t sequence{};
    uint64_t generation{};
    bool matches(const VcpAbiEventV1& event, uint64_t boundGeneration) const noexcept {
        return generation && generation == boundGeneration && epoch && sequence &&
               epoch == event.epoch && sequence == event.sequence;
    }
};

// The host supplies native frame/world identity and, when available, the
// corresponding Core stamp. The sampler resolves its own world data at call
// time. Neither an event payload nor any vehicle/pool reference is retained.
class TrafficFrameAdapter final {
public:
    using Sample = void (*)(void*, TrafficFrame) noexcept;

    TrafficFrameAdapter(uint64_t world, Sample sample, void* context) noexcept
        : world_(world), sample_(sample), context_(context) {}
    TrafficFrameAdapter(const TrafficFrameAdapter&) = delete;
    TrafficFrameAdapter& operator=(const TrafficFrameAdapter&) = delete;

    VcpAbiResult attach(VcpAbiQuery query) noexcept;
    VcpAbiResult detach() noexcept;

    bool openFrame(TrafficFrame frame, TrafficCoreStamp stamp = {}) noexcept;
    bool nativeTick(TrafficFrame frame) noexcept;
    bool finishFrame() noexcept;
    bool planRestart(uint64_t nextWorld, TrafficCoreStamp stamp = {}) noexcept;
    bool nativeRestart(uint64_t nextWorld) noexcept;
    uint64_t world() const noexcept { return world_; }

private:
    VcpAbiResult guard() const noexcept;
    void consume() noexcept;
    bool commitRestart(uint64_t nextWorld) noexcept;
    static void VCP_ABI_CALL receive(void* data, const VcpAbiEventV1* event) noexcept;

    const std::thread::id owner_ = std::this_thread::get_id();
    uint64_t world_;
    const Sample sample_;
    void* const context_;
    std::array<VcpAbiSubscriptionV1, 2> tokens_{};
    VcpAbiUnregisterV1 unsubscribe_{};
    uint64_t boundGeneration_{};
    TrafficFrame frame_{};
    TrafficCoreStamp tickStamp_{};
    TrafficCoreStamp restartStamp_{};
    uint64_t pendingWorld_{};
    bool coreActive_{};
    bool open_{};
    bool nativeSeen_{};
    bool consumed_{};
    bool running_{};
    bool restartUnmapped_{};
};

} // namespace vcp::compat::abi

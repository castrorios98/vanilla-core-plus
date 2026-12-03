#include "traffic_frame_adapter.hpp"

namespace vcp::compat::abi {
namespace {

constexpr uint32_t required = VCP_ABI_CAP_TICK | VCP_ABI_CAP_RESTART;
constexpr std::array<uint32_t, 2> sites{VCP_ABI_TICK, VCP_ABI_RESTART};

} // namespace

VcpAbiResult TrafficFrameAdapter::guard() const noexcept {
    if (owner_ != std::this_thread::get_id()) return VCP_ABI_WRONG_THREAD;
    return running_ ? VCP_ABI_BUSY : VCP_ABI_OK;
}

VcpAbiResult TrafficFrameAdapter::attach(VcpAbiQuery query) noexcept {
    if (auto status = guard(); status != VCP_ABI_OK) return status;
    if (unsubscribe_) return VCP_ABI_BUSY;
    if (!query) return VCP_ABI_ABSENT;
    VcpAbiTableV1_1 api{};
    auto status = query(VCP_ABI_MAJOR, VCP_ABI_MINOR_PROJECT_ID, &api.v1, sizeof(api));
    if (status != VCP_ABI_OK) return status;
    if (api.v1.major != VCP_ABI_MAJOR || api.v1.minor < VCP_ABI_MINOR_PROJECT_ID) return VCP_ABI_VERSION;
    if (api.v1.struct_size < sizeof(api) || api.v1.reserved || !api.discover_project ||
        !api.v1.subscribe || !api.v1.unsubscribe) return VCP_ABI_INVALID;
    VcpAbiProviderV1 provider{};
    status = api.discover_project(VCP_ABI_PROJECT_CORE_PLUS, required, 0, &provider, sizeof(provider));
    if (status != VCP_ABI_OK) return status;
    if (provider.struct_size < sizeof(provider) || provider.reserved ||
        !provider.generation || provider.generation == UINT64_MAX) return VCP_ABI_INVALID;
    if ((provider.capabilities & provider.negotiated & required) != required) return VCP_ABI_UNSUPPORTED;

    unsubscribe_ = api.v1.unsubscribe;
    for (std::size_t i = 0; i < sites.size(); ++i) {
        const VcpAbiSubscribeV1 request{sizeof(request), 0, provider.generation, sites[i],
                                        VCP_ABI_PROJECT_TRAFFIC_AI, receive, this};
        status = api.v1.subscribe(&request, &tokens_[i], sizeof(tokens_[i]));
        if (status != VCP_ABI_OK) {
            const auto reverted = detach();
            return reverted == VCP_ABI_OK ? status : reverted;
        }
    }
    boundGeneration_ = provider.generation;
    coreActive_ = true;
    return VCP_ABI_OK;
}

VcpAbiResult TrafficFrameAdapter::detach() noexcept {
    if (auto status = guard(); status != VCP_ABI_OK) return status;
    coreActive_ = false;
    boundGeneration_ = 0;
    VcpAbiResult failure = VCP_ABI_OK;
    for (auto& token : tokens_) {
        if (!token.serial) continue;
        const auto removed = unsubscribe_(&token);
        if (removed == VCP_ABI_OK) token = {};
        else if (failure == VCP_ABI_OK) failure = removed;
    }
    if (failure == VCP_ABI_OK) unsubscribe_ = nullptr;
    return failure;
}

bool TrafficFrameAdapter::openFrame(TrafficFrame frame, TrafficCoreStamp stamp) noexcept {
    if (guard() != VCP_ABI_OK || open_ || restartUnmapped_ || !world_ || frame.world != world_ ||
        frame.number <= frame_.number) return false;
    frame_ = frame;
    tickStamp_ = stamp;
    open_ = true;
    consumed_ = nativeSeen_ = false;
    return true;
}

bool TrafficFrameAdapter::nativeTick(TrafficFrame frame) noexcept {
    if (guard() != VCP_ABI_OK || !open_ || !frame_.matches(frame)) return false;
    nativeSeen_ = true;
    if (!unsubscribe_) consume();
    return true;
}

bool TrafficFrameAdapter::finishFrame() noexcept {
    if (guard() != VCP_ABI_OK || !open_) return false;
    if (!unsubscribe_ && nativeSeen_) consume();
    open_ = false;
    return true;
}

bool TrafficFrameAdapter::planRestart(uint64_t nextWorld, TrafficCoreStamp stamp) noexcept {
    if (guard() != VCP_ABI_OK || pendingWorld_ || nextWorld <= world_) return false;
    pendingWorld_ = nextWorld;
    restartStamp_ = stamp;
    return true;
}

bool TrafficFrameAdapter::nativeRestart(uint64_t nextWorld) noexcept {
    return guard() == VCP_ABI_OK && commitRestart(nextWorld);
}

bool TrafficFrameAdapter::commitRestart(uint64_t nextWorld) noexcept {
    if (!pendingWorld_ || nextWorld != pendingWorld_) return false;
    world_ = nextWorld;
    pendingWorld_ = 0;
    restartUnmapped_ = false;
    open_ = false;
    frame_ = {};
    tickStamp_ = {};
    nativeSeen_ = consumed_ = false;
    return true;
}

void TrafficFrameAdapter::consume() noexcept {
    if (consumed_) return;
    consumed_ = true;
    running_ = true;
    sample_(context_, frame_);
    running_ = false;
}

void VCP_ABI_CALL TrafficFrameAdapter::receive(void* data, const VcpAbiEventV1* event) noexcept {
    auto& self = *static_cast<TrafficFrameAdapter*>(data);
    if (!self.coreActive_ || self.guard() != VCP_ABI_OK || event->struct_size < sizeof(*event)) return;
    if (event->site == VCP_ABI_RESTART) {
        if (self.restartStamp_.matches(*event, self.boundGeneration_)) {
            // A native-first announcement may have already committed it.
            self.commitRestart(self.pendingWorld_);
            self.restartStamp_ = {};
        } else {
            self.open_ = false;
            self.restartUnmapped_ = true;
        }
    }
    if (event->site == VCP_ABI_TICK && self.open_ &&
        self.tickStamp_.matches(*event, self.boundGeneration_)) {
        self.consume();
    }
}

} // namespace vcp::compat::abi

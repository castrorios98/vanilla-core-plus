#include "gateway.hpp"
#include "native_frame_clock.hpp"

#include <cstdlib>
#include <iostream>

namespace {

using namespace vcp::compat;
using namespace vcp::compat::abi;

#define CHECK(condition) do { if (!(condition)) { std::cerr << "Line " << __LINE__ \
    << ": " << #condition << '\n'; return false; } } while (false)

struct Sampler {
    unsigned calls{};
    TrafficFrame last{};

    static void observe(void* data, TrafficFrame frame) noexcept {
        auto& self = *static_cast<Sampler*>(data);
        ++self.calls;
        self.last = frame;
    }
};

// Model of one native callback. It owns the entire open/notify/dispatch/close
// interval. The SDK, game timer and world objects are not linked in this host.
class PostProcessHost final {
public:
    void boundary() noexcept { clock_.notifyBoundary(); }

    bool connect(uint64_t generation, uint64_t epoch) {
        CHECK(adapter_.attach(VanillaPlus_QueryAbi) == VCP_ABI_OK);
        generation_ = generation;
        epoch_ = epoch;
        return true;
    }

    bool disconnect() {
        CHECK(adapter_.detach() == VCP_ABI_OK);
        generation_ = epoch_ = 0;
        return true;
    }

    bool post(uint32_t counter, bool ready, FrameStatus expected, TrafficFrame key = {}) {
        const auto before = samples_.calls;
        const auto observed = clock_.postProcess(counter, ready);
        CHECK(observed.status == expected);
        if (observed.status != FrameStatus::Accepted) {
            CHECK(samples_.calls == before && observed.frame.matches({}));
            return true;
        }
        CHECK(observed.frame.matches(key));
        if (key.world != adapter_.world()) {
            if (generation_ && adapter_.world()) {
                ++epoch_;
                CHECK(adapter_.planRestart(key.world, {epoch_, 1, generation_}));
                CHECK(gateway().publish(generation_, VCP_ABI_RESTART, {epoch_, 1}) == VCP_ABI_OK);
            } else {
                CHECK(adapter_.planRestart(key.world) && adapter_.nativeRestart(key.world));
            }
        }
        CHECK(adapter_.openFrame(key, {epoch_, key.number, generation_}));
        CHECK(adapter_.nativeTick(key));
        if (generation_) {
            CHECK(samples_.calls == before);
            CHECK(gateway().publish(generation_, VCP_ABI_TICK, {epoch_, key.number}) == VCP_ABI_OK);
        }
        CHECK(adapter_.finishFrame() && samples_.calls == before + 1 && samples_.last.matches(key));
        return true;
    }

    unsigned calls() const noexcept { return samples_.calls; }

private:
    NativeFrameClock clock_;
    Sampler samples_;
    TrafficFrameAdapter adapter_{0, Sampler::observe, &samples_};
    uint64_t generation_{};
    uint64_t epoch_{};
};

bool rolloverAndReadiness() {
    PostProcessHost host;
    CHECK(host.post(70, true, FrameStatus::NeedsBoundary));
    host.boundary();
    CHECK(host.post(0, false, FrameStatus::NotReady));
    CHECK(host.post(UINT32_MAX - 1, true, FrameStatus::Accepted, {1, 1}));
    CHECK(host.post(UINT32_MAX, true, FrameStatus::Accepted, {1, 2}));
    CHECK(host.post(0, true, FrameStatus::Accepted, {1, 3}));
    CHECK(host.post(0, true, FrameStatus::Duplicate));
    CHECK(host.post(9, true, FrameStatus::Accepted, {1, 4}));
    CHECK(host.post(8, true, FrameStatus::NeedsBoundary));
    CHECK(host.post(10, true, FrameStatus::NeedsBoundary));
    host.boundary();
    CHECK(host.post(0, true, FrameStatus::Accepted, {2, 1}));
    CHECK(host.post(uint32_t{1} << 31, true, FrameStatus::NeedsBoundary));
    host.boundary();
    CHECK(host.post(20, true, FrameStatus::Accepted, {3, 1}));
    CHECK(host.post(21, false, FrameStatus::NotReady));
    CHECK(host.post(22, true, FrameStatus::NeedsBoundary));
    CHECK(host.calls() == 6);
    return true;
}

bool nativeSequence() {
    PostProcessHost host;
    const Sites bytes{};
    SiteLedger ledger(bytes, bytes);
    Coordinator provider(ledger, 1, 41, VCP_ABI_CAP_TICK | VCP_ABI_CAP_RESTART);

    host.boundary();
    CHECK(host.post(300, true, FrameStatus::Accepted, {1, 1}));
    // In-game pause still reaches post-Process. Duplicate delivery does not
    // produce a sample. Frontend/auxiliary timer updates advance raw only.
    CHECK(host.post(301, true, FrameStatus::Accepted, {1, 2}));
    CHECK(host.post(301, true, FrameStatus::Duplicate));
    CHECK(host.post(450, true, FrameStatus::Accepted, {1, 3}));
    CHECK(provider.start() == Result::Ok && gateway().mount(provider) == VCP_ABI_OK);
    CHECK(host.connect(1, 41));
    CHECK(host.post(451, true, FrameStatus::Accepted, {1, 4}));
    CHECK(host.post(451, true, FrameStatus::Duplicate));

    // Save restores the same counter. Early restart notification invalidates
    // but produces no traffic, and world readiness is required to reopen.
    host.boundary();
    CHECK(host.post(0, false, FrameStatus::NotReady));
    CHECK(host.post(451, true, FrameStatus::Accepted, {2, 1}));
    host.boundary(); // Save restores a larger value.
    CHECK(host.post(9000, true, FrameStatus::Accepted, {3, 1}));
    host.boundary(); // Failed load/reinitialization may notify more than once.
    host.boundary();
    CHECK(host.post(0, false, FrameStatus::NotReady));
    CHECK(host.post(1, true, FrameStatus::Accepted, {4, 1}));
    CHECK(host.post(2, true, FrameStatus::Accepted, {4, 2}));

    CHECK(host.disconnect() && gateway().retire(1) == VCP_ABI_OK);
    CHECK(host.post(2, true, FrameStatus::Duplicate));
    CHECK(host.post(3, true, FrameStatus::Accepted, {4, 3}));
    CHECK(host.calls() == 9);
    return true;
}

} // namespace

int main() {
    if (!rolloverAndReadiness() || !nativeSequence()) return EXIT_FAILURE;
    std::cout << "Native clock: pause and gaps, wrap, load/failed load, readiness and single dispatch passed\n";
    return EXIT_SUCCESS;
}

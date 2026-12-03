#include "gateway.hpp"
#include "hook_ownership.hpp"
#include "native_frame_clock.hpp"

#include <cstdlib>
#include <iostream>

namespace {

using namespace vcp::compat;
using namespace vcp::compat::abi;
using Node = HookNode;

#define CHECK(condition) do { if (!(condition)) { std::cerr << "Line " << __LINE__ \
    << ": " << #condition << '\n'; return false; } } while (false)

ChainProof known(uint64_t revision) noexcept {
    return {revision, 7, 17, {{
        {Node::Traffic, Node::Original},
        {Node::SilentPatch, Node::Original},
        {Node::SilentPatch, Node::Original}
    }}, Node::Traffic, true};
}

bool rejectUnverified() {
    HookOwnership gate(known(0));
    auto proof = known(1);
    proof.build = 8;
    CHECK(gate.admit(proof) == VCP_ABI_CONFLICT);
    proof = known(2);
    proof.loader = 18;
    CHECK(gate.admit(proof) == VCP_ABI_CONFLICT);
    proof = known(3);
    proof.publisher = Node::Unknown;
    CHECK(gate.admit(proof) == VCP_ABI_CONFLICT);
    proof = known(4);
    proof.restartBoundary = false;
    CHECK(gate.admit(proof) == VCP_ABI_CONFLICT);
    proof = known(5);
    proof.paths[0] = {Node::Traffic, Node::Traffic, Node::Original};
    CHECK(gate.admit(proof) == VCP_ABI_CONFLICT);
    proof = known(6);
    proof.paths[1] = {Node::SilentPatch, Node::Unknown, Node::Original};
    CHECK(gate.admit(proof) == VCP_ABI_CONFLICT);
    proof = known(7);
    proof.paths[2] = {Node::Original};
    CHECK(gate.admit(proof) == VCP_ABI_CONFLICT);
    proof = known(8);
    proof.paths[1] = {Node::Original, Node::SilentPatch};
    CHECK(gate.admit(proof) == VCP_ABI_CONFLICT);
    CHECK(gate.admit(known(8)) == VCP_ABI_STALE);
    CHECK(gate.admit(known(9)) == VCP_ABI_OK);
    CHECK(gate.admit(known(10)) == VCP_ABI_BUSY);
    proof = known(9);
    proof.paths[1][1] = Node::Unknown; // Even a same-revision mismatch revokes.
    CHECK(!gate.allows(proof) && gate.draining() && !gate.allows(known(9)));
    gate.confirmRemoval(VCP_ABI_BUSY);
    CHECK(gate.admit(known(10)) == VCP_ABI_BUSY);
    gate.confirmRemoval(VCP_ABI_OK);
    CHECK(gate.admit(known(9)) == VCP_ABI_STALE);
    return true;
}

VcpAbiUnregisterV1 originalRemoval{};
bool refuseOnce{};
VcpAbiResult VCP_ABI_CALL removeWithFault(const VcpAbiSubscriptionV1* token) noexcept {
    if (!refuseOnce) return originalRemoval(token);
    refuseOnce = false;
    return VCP_ABI_BUSY;
}
VcpAbiResult VCP_ABI_CALL queryWithFault(uint32_t major, uint32_t minor, VcpAbiTableV1* out,
                                       uint32_t size) noexcept {
    const auto result = VanillaPlus_QueryAbi(major, minor, out, size);
    if (result == VCP_ABI_OK) {
        originalRemoval = out->unsubscribe;
        out->unsubscribe = removeWithFault;
    }
    return result;
}

// Existing, synthetic restart wrappers and callback. Core has no API to
// install, detach, edit, or run a wrapper in this chain.
class Host final {
public:
    void boot() noexcept { clock_.notifyBoundary(); }

    void existingRestart() noexcept {
        preserveRestart(first_);
        clock_.notifyBoundary();
    }
    void existingLoadRecovery() noexcept { preserveRestart(second_); }

    VcpAbiResult connect(const ChainProof& proof, VcpAbiQuery query) noexcept {
        const auto admitted = ownership_.admit(proof);
        if (admitted != VCP_ABI_OK) return admitted;
        const auto result = adapter_.attach(query);
        if (result != VCP_ABI_OK) disconnect();
        return result;
    }

    VcpAbiResult disconnect() noexcept {
        ownership_.suspend();
        const auto result = adapter_.detach();
        ownership_.confirmRemoval(result);
        return result;
    }

    bool trafficCallback(const ChainProof& proof, uint32_t raw, bool ready,
                         unsigned samples, unsigned coreTicks) {
        bool core = ownership_.allows(proof);
        if (ownership_.draining()) disconnect();
        const auto timed = clock_.postProcess(raw, ready);
        if (timed.status != FrameStatus::Accepted) {
            CHECK(samples_ == samples && ticks_ == coreTicks);
            return true;
        }
        const auto frame = timed.frame;
        if (frame.world != adapter_.world()) {
            if (core && adapter_.world()) {
                ++epoch_;
                CHECK(adapter_.planRestart(frame.world, {epoch_, 1, 1}));
                if (gateway().publish(1, VCP_ABI_RESTART, {epoch_, 1}) == VCP_ABI_OK) {
                    ++restarts_;
                } else {
                    core = false;
                    disconnect();
                    CHECK(adapter_.nativeRestart(frame.world));
                }
            } else {
                CHECK(adapter_.planRestart(frame.world) && adapter_.nativeRestart(frame.world));
            }
        }
        CHECK(adapter_.openFrame(frame, {epoch_, frame.number, 1}));
        const unsigned before = samples_;
        CHECK(adapter_.nativeTick(frame));
        if (core) {
            CHECK(samples_ == before);
            if (gateway().publish(1, VCP_ABI_TICK, {epoch_, frame.number}) == VCP_ABI_OK) ++ticks_;
            else disconnect();
        }
        CHECK(adapter_.finishFrame() && samples_ == samples && ticks_ == coreTicks);
        return true;
    }

    bool restartChainPreserved() const noexcept {
        // Each existing wrapper surrounds the single original call once.
        return first_ == 123 && second_ == 123 && restarts_ == 1 && adapter_.world() == 2;
    }

private:
    static void preserveRestart(unsigned& trace) noexcept {
        trace = trace * 10 + 1; // SilentPatch before
        trace = trace * 10 + 2; // existing original
        trace = trace * 10 + 3; // SilentPatch after
    }
    static void sample(void* data, TrafficFrame) noexcept { ++static_cast<Host*>(data)->samples_; }

    HookOwnership ownership_{known(0)};
    NativeFrameClock clock_;
    TrafficFrameAdapter adapter_{0, sample, this};
    uint64_t epoch_ = 71;
    unsigned samples_{}, ticks_{}, restarts_{}, first_{}, second_{};
};

bool routingAndRecovery() {
    const Sites bytes{};
    SiteLedger ledger(bytes, bytes), otherLedger(bytes, bytes);
    Coordinator provider(ledger, 1, 71, VCP_ABI_CAP_TICK | VCP_ABI_CAP_RESTART);
    Coordinator rival(otherLedger, 2, 1);
    Host host;
    host.boot();
    auto unknown = known(1);
    unknown.paths[0] = {Node::Unknown, Node::Traffic, Node::Original};
    CHECK(host.connect(unknown, VanillaPlus_QueryAbi) == VCP_ABI_CONFLICT);
    CHECK(host.trafficCallback(unknown, 100, true, 1, 0));
    CHECK(host.connect(known(2), VanillaPlus_QueryAbi) == VCP_ABI_ABSENT);
    CHECK(host.trafficCallback(known(2), 101, true, 2, 0));

    CHECK(provider.start() == Result::Ok && gateway().mount(provider) == VCP_ABI_OK);
    CHECK(host.connect(known(3), queryWithFault) == VCP_ABI_OK);
    CHECK(host.connect(known(4), VanillaPlus_QueryAbi) == VCP_ABI_BUSY);
    CHECK(host.trafficCallback(known(3), 102, true, 3, 1));
    CHECK(host.trafficCallback(known(3), 102, true, 3, 1));
    host.existingRestart();
    host.existingLoadRecovery();
    CHECK(host.trafficCallback(known(3), 0, false, 3, 1));
    CHECK(host.trafficCallback(known(3), 102, true, 4, 2));
    CHECK(host.restartChainPreserved());

    unknown.revision = 4;
    refuseOnce = true;
    CHECK(host.trafficCallback(unknown, 103, true, 4, 2) && !refuseOnce);
    CHECK(gateway().retire(1) == VCP_ABI_BUSY);
    CHECK(host.trafficCallback(unknown, 104, true, 5, 2));
    CHECK(host.connect(known(3), VanillaPlus_QueryAbi) == VCP_ABI_STALE);
    CHECK(host.connect(known(4), VanillaPlus_QueryAbi) == VCP_ABI_STALE);
    CHECK(host.connect(known(5), VanillaPlus_QueryAbi) == VCP_ABI_OK);
    CHECK(host.trafficCallback(known(5), 104, true, 5, 2));
    CHECK(host.trafficCallback(known(5), 105, true, 6, 3));
    CHECK(rival.start() == Result::Ok && gateway().mount(rival, VCP_ABI_PROJECT_GPS) == VCP_ABI_OK);
    CHECK(host.trafficCallback(known(5), 106, true, 7, 3));
    CHECK(gateway().retire(2) == VCP_ABI_OK && gateway().retire(1) == VCP_ABI_OK);
    CHECK(host.trafficCallback(unknown, 106, true, 7, 3));
    CHECK(host.trafficCallback(unknown, 107, true, 8, 3));
    CHECK(host.restartChainPreserved());
    return true;
}

} // namespace

int main() {
    if (!rejectUnverified() || !routingAndRecovery()) return EXIT_FAILURE;
    std::cout << "Hook ownership: unknown and stale proofs rejected; existing chain preserved; single delivery and fallback passed\n";
    return EXIT_SUCCESS;
}

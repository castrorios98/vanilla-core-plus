#include "gateway.hpp"
#include "traffic_frame_adapter.hpp"

#include "src/core/geometric_candidate.hpp"
#include "src/core/window_log.hpp"

#include <Windows.h>

#include <array>
#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {

using namespace vcp::compat;
using namespace vcp::compat::abi;
constexpr uint32_t required = VCP_ABI_CAP_TICK | VCP_ABI_CAP_RESTART;

#define CHECK(condition) do { if (!(condition)) { std::cerr << "Line " << __LINE__ \
    << ": " << #condition << '\n'; return false; } } while (false)

struct MemorySink {
    std::array<char, 4096> bytes{};
    std::size_t used{};
    bool closeFault{};

    bool open(const char* mode) noexcept {
        if (*mode == 'w') used = 0;
        return true;
    }
    template<class... Args>
    bool append(const char* format, Args... args) noexcept {
        const auto room = bytes.size() - used;
        const auto count = std::snprintf(bytes.data() + used, room, format, args...);
        if (count < 0 || static_cast<std::size_t>(count) >= room) return false;
        used += static_cast<std::size_t>(count);
        return true;
    }
    bool close() const noexcept { return !closeFault; }
    std::string_view contents() const noexcept { return {bytes.data(), used}; }
};

struct Diagnostic {
    MemorySink sink;
    traffic::WindowLogState log{};
    TrafficFrame last{};
    uint64_t expectedWorld = 9;
    unsigned calls{}, windows{}, slots{};
    double gapSum{};
    bool coherent = true;

    bool start() noexcept {
        return traffic::writeLogHeader(sink,
            "Traffic AI passive D3 | raw telemetry only | 8 slots/frame | no vehicle writes | format=2 | require matching record_seq and record_end")
            == traffic::LogStatus::ok;
    }

    static void sample(void* data, TrafficFrame frame) noexcept {
        auto& self = *static_cast<Diagnostic*>(data);
        if (frame.world != self.expectedWorld ||
            (frame.world == self.last.world && frame.number <= self.last.number)) {
            self.coherent = false;
            return;
        }
        self.last = frame;
        const traffic::RoadPose ego{0, 0, 0, 1, 0, 2, 1};
        const traffic::RoadPose other{frame.world == 9 ? 12.0 : 14.0, 0, 0, 1, 0, 2, 1};
        const auto result = traffic::geometricCandidate(ego, other);
        if (!result) { self.coherent = false; return; }
        self.gapSum += result->estimatedGap;
        self.slots += 8;
        if (++self.calls % 300 != 0) return;
        self.sink.closeFault = ++self.windows == 2;
        const auto status = traffic::writeLogWindow(self.sink, self.log, [&](auto& writer) {
            return writer.append("slots=%u geo_gap_mean=%.4f", self.slots, self.gapSum / 300.0);
        });
        const auto expected = self.sink.closeFault ? traffic::LogStatus::closeFailed : traffic::LogStatus::ok;
        self.coherent &= status == expected;
        self.slots = 0;
        self.gapSum = 0;
    }
};

bool continuity(Diagnostic& diagnostic, bool integrate) {
    CHECK(diagnostic.start());
    auto& host = gateway();
    const Sites bytes{};
    SiteLedger ledger(bytes, bytes);
    Coordinator initial(ledger, 1, 1, required), replacement(ledger, 2, 21, required);
    TrafficFrameAdapter adapter(9, Diagnostic::sample, &diagnostic);
    CHECK(adapter.attach(nullptr) == VCP_ABI_ABSENT);
    CHECK(adapter.attach(VanillaPlus_QueryAbi) == VCP_ABI_ABSENT);
    bool connected = false;
    uint64_t generation = 1, brokerEpoch = 1;
    for (uint64_t step = 1; step <= 1200; ++step) {
        if (step == 451 || step == 1001) {
            const bool coreFirst = integrate && step == 451;
            const uint64_t nextWorld = step == 451 ? 10 : 11;
            const TrafficFrame expired{adapter.world(), step == 451 ? 451u : 551u};
            const uint64_t nextBrokerEpoch = brokerEpoch + 1;
            CHECK(adapter.openFrame(expired, {brokerEpoch, step * 3, generation}));
            CHECK(adapter.planRestart(nextWorld, {nextBrokerEpoch, 1, generation}));
            if (!coreFirst) CHECK(adapter.nativeRestart(nextWorld));
            if (integrate) {
                CHECK(host.publish(generation, VCP_ABI_RESTART, {nextBrokerEpoch, 1}) == VCP_ABI_OK);
                CHECK(!adapter.nativeRestart(nextWorld));
                CHECK(host.publish(generation, VCP_ABI_TICK, {brokerEpoch, step * 3}) == VCP_ABI_INVALID);
            }
            CHECK(adapter.world() == nextWorld && !adapter.nativeTick(expired) && !adapter.finishFrame());
            diagnostic.expectedWorld = nextWorld;
            brokerEpoch = nextBrokerEpoch;
        }
        const TrafficFrame frame{adapter.world(), step <= 450 ? step : step - (step <= 1000 ? 450 : 1000)};
        const uint64_t sequence = step * 3;
        const uint64_t expectedGeneration = step == 751 ? 2 : generation;
        CHECK(adapter.openFrame(frame, {brokerEpoch, sequence, expectedGeneration}));
        if (integrate && (step == 151 || step == 751)) {
            // The native callback already consumed this frame before handover.
            CHECK(adapter.nativeTick(frame));
            generation = step == 151 ? 1 : 2;
            auto& provider = step == 151 ? initial : replacement;
            CHECK(provider.start() == Result::Ok && host.mount(provider) == VCP_ABI_OK);
            CHECK(adapter.attach(VanillaPlus_QueryAbi) == VCP_ABI_OK);
            CHECK(adapter.attach(VanillaPlus_QueryAbi) == VCP_ABI_BUSY);
            connected = true;
        }
        if (integrate && step == 450) {
            CHECK(host.publish(generation, VCP_ABI_TICK, {brokerEpoch, sequence - 1}) == VCP_ABI_OK);
            CHECK(diagnostic.calls == step - 1);
        }
        if (step % 2) CHECK(adapter.nativeTick(frame));
        if (connected) CHECK(host.publish(generation, VCP_ABI_TICK, {brokerEpoch, sequence}) == VCP_ABI_OK);
        if (integrate && step == 601) {
            CHECK(adapter.detach() == VCP_ABI_OK && host.retire(generation) == VCP_ABI_OK);
            connected = false;
        }
        CHECK(adapter.nativeTick(frame));
        CHECK(adapter.finishFrame() && !adapter.openFrame(frame));
        CHECK(diagnostic.coherent && diagnostic.calls == step);
        if (step == 750) brokerEpoch = 21;
    }
    if (connected) CHECK(adapter.detach() == VCP_ABI_OK && host.retire(generation) == VCP_ABI_OK);
    CHECK(diagnostic.windows == 4 && diagnostic.log.next == 5);
    CHECK(diagnostic.log.closeErrors == 1 && diagnostic.log.unconfirmed == 1);
    return true;
}

struct Counter {
    unsigned calls{};
    static void sample(void* data, TrafficFrame) noexcept { ++static_cast<Counter*>(data)->calls; }
};

VcpAbiUnregisterV1 originalRemoval{};
bool refuseRemoval{};
VcpAbiResult VCP_ABI_CALL removeWithFault(const VcpAbiSubscriptionV1* token) noexcept {
    if (!refuseRemoval) return originalRemoval(token);
    refuseRemoval = false;
    return VCP_ABI_BUSY;
}
VcpAbiResult VCP_ABI_CALL queryWithFault(uint32_t major, uint32_t minor, VcpAbiTableV1* out,
                                       uint32_t size) noexcept {
    const auto status = VanillaPlus_QueryAbi(major, minor, out, size);
    if (status == VCP_ABI_OK) {
        originalRemoval = out->unsubscribe;
        out->unsubscribe = removeWithFault;
    }
    return status;
}

bool recover() {
    auto& host = gateway();
    const Sites expected{};
    Sites observed{};
    SiteLedger ledger(observed, expected);
    Coordinator incomplete(ledger, 3, 1, VCP_ABI_CAP_TICK), full(ledger, 4, 5, required);
    Counter calls;
    TrafficFrameAdapter adapter(90, Counter::sample, &calls);
    CHECK(incomplete.start() == Result::Ok && host.mount(incomplete) == VCP_ABI_OK);
    CHECK(adapter.attach(VanillaPlus_QueryAbi) == VCP_ABI_UNSUPPORTED);
    CHECK(adapter.openFrame({90, 1}) && adapter.nativeTick({90, 1}) && adapter.finishFrame());
    CHECK(calls.calls == 1 && host.retire(3) == VCP_ABI_OK);
    CHECK(full.start() == Result::Ok && host.mount(full) == VCP_ABI_OK);
    CHECK(adapter.attach(queryWithFault) == VCP_ABI_OK);
    bool accepted = true;
    VcpAbiResult workerDetach = VCP_ABI_OK;
    std::thread worker([&] {
        accepted = adapter.openFrame({90, 2}, {5, 2, 4});
        workerDetach = adapter.detach();
    });
    worker.join();
    CHECK(!accepted && workerDetach == VCP_ABI_WRONG_THREAD);

    // No autonomous promotion on a silent Core while it still owns delivery.
    CHECK(adapter.openFrame({90, 2}, {5, 2, 4}) && adapter.nativeTick({90, 2}) && adapter.finishFrame());
    CHECK(calls.calls == 1);
    // An otherwise identical seal for the retired provider cannot authorize a sample.
    CHECK(adapter.openFrame({90, 3}, {5, 3, 3}) && adapter.nativeTick({90, 3}));
    CHECK(host.publish(4, VCP_ABI_TICK, {5, 3}) == VCP_ABI_OK && calls.calls == 1);
    CHECK(adapter.finishFrame());
    CHECK(adapter.openFrame({90, 4}, {5, 4, 4}) && adapter.nativeTick({90, 4}));
    CHECK(host.publish(4, VCP_ABI_RESTART, {6, 1}) == VCP_ABI_OK);
    CHECK(!adapter.finishFrame() && !adapter.openFrame({90, 5}, {6, 1, 4}));
    CHECK(adapter.planRestart(91) && adapter.nativeRestart(91));
    CHECK(adapter.openFrame({91, 1}, {6, 1, 4}) && adapter.nativeTick({91, 1}));
    observed[VCP_ABI_RADAR_MAP][0] = 1;
    CHECK(host.publish(4, VCP_ABI_TICK, {6, 1}) == VCP_ABI_CONFLICT);
    refuseRemoval = true;
    CHECK(adapter.detach() == VCP_ABI_BUSY && host.retire(4) == VCP_ABI_BUSY);
    CHECK(adapter.nativeTick({91, 1}) && calls.calls == 1);
    CHECK(adapter.attach(VanillaPlus_QueryAbi) == VCP_ABI_BUSY);
    CHECK(adapter.detach() == VCP_ABI_OK && adapter.finishFrame() && calls.calls == 2);
    CHECK(host.retire(4) == VCP_ABI_OK);
    CHECK(host.publish(4, VCP_ABI_TICK, {6, 1}) == VCP_ABI_STALE);
    CHECK(!adapter.nativeTick({91, 1}) && !adapter.nativeTick({90, 3}) && calls.calls == 2);
    return true;
}

bool measure(bool useCore) {
    auto& host = gateway();
    const Sites bytes{};
    SiteLedger ledger(bytes, bytes);
    Coordinator provider(ledger, 5, 1, required);
    Counter counter;
    TrafficFrameAdapter adapter(1, Counter::sample, &counter);
    if (useCore) {
        CHECK(provider.start() == Result::Ok && host.mount(provider) == VCP_ABI_OK);
        CHECK(adapter.attach(VanillaPlus_QueryAbi) == VCP_ABI_OK);
    }
    constexpr unsigned frames = 50000;
    LARGE_INTEGER start{}, end{}, frequency{};
    IO_COUNTERS before{}, after{};
    const auto process = GetCurrentProcess();
    CHECK(QueryPerformanceFrequency(&frequency) && GetProcessIoCounters(process, &before));
    CHECK(QueryPerformanceCounter(&start));
    for (unsigned frame = 1; frame <= frames; ++frame) {
        CHECK(adapter.openFrame({1, frame}, {1, frame, 5}) && adapter.nativeTick({1, frame}));
        if (useCore) CHECK(host.publish(5, VCP_ABI_TICK, {1, frame}) == VCP_ABI_OK);
        CHECK(adapter.finishFrame());
    }
    CHECK(QueryPerformanceCounter(&end) && GetProcessIoCounters(process, &after));
    CHECK(counter.calls == frames);
    CHECK(after.ReadOperationCount == before.ReadOperationCount &&
          after.WriteOperationCount == before.WriteOperationCount);
    if (useCore) CHECK(adapter.detach() == VCP_ABI_OK && host.retire(5) == VCP_ABI_OK);
    const double ns = 1e9 * static_cast<double>(end.QuadPart - start.QuadPart) /
                      static_cast<double>(frequency.QuadPart) / frames;
    std::cout << (useCore ? "Core" : "Standalone") << ": " << frames << " frames, " << ns
              << " ns/frame, one sample/frame, zero read/write operations\n";
    return true;
}

bool verify() {
    Diagnostic standalone, switched;
    CHECK(continuity(standalone, false) && continuity(switched, true));
    CHECK(standalone.sink.contents() == switched.sink.contents());
    CHECK(switched.sink.contents().find("record_seq=3 unconfirmed_windows=1 log_open_errors=0 "
                                       "log_write_errors=0 log_close_errors=1 record_end=3")
          != std::string_view::npos);
    std::cout << "D3: 1200 samples, four format-2 windows byte-identical across handovers and restart\n";
    CHECK(recover());
    std::cout << "Recovery: invalid frames, incompatible provider, conflict, failed detach and safe fallback passed\n";
    return measure(false) && measure(true);
}

} // namespace

int main() { return verify() ? EXIT_SUCCESS : EXIT_FAILURE; }

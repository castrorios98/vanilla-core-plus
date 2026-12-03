#include "compat_abi/gateway.hpp"
#include "process_resources.hpp"
#include "vcp/frame_time_window.hpp"
#include "vcp/log_buffer.hpp"
#include "vcp/patch_registry.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <limits>

namespace {

using namespace vcp;
using namespace vcp::compat;
using namespace vcp::compat::abi;
constexpr auto clients = TickBroker::capacity;
constexpr std::size_t epochsPerWindow = 40;
constexpr std::uint64_t framesPerBatch = 4096;
constexpr std::uint64_t batches = 3;

#define CHECK(condition) do { if (!(condition)) { std::cerr << "Line " << __LINE__ \
    << ": " << #condition << '\n'; return false; } } while (false)

struct Delivery {
    std::uint64_t epoch{};
    std::uint64_t calls{};
    std::uint64_t lastSequence{};
    bool valid{true};
};

void VCP_ABI_CALL record(void* context, const VcpAbiEventV1* event) noexcept {
    auto& seen = *static_cast<Delivery*>(context);
    if (event->epoch != seen.epoch || event->sequence <= seen.lastSequence) seen.valid = false;
    ++seen.calls;
    seen.lastSequence = event->sequence;
}

bool exerciseBuffers() {
    BoundedLog log;
    constexpr auto logCapacity = BoundedLog::kCapacity;
    std::array<char, BoundedLog::kMessageCapacity + 17> text{};
    text.fill('x');
    const std::string_view longMessage(text.data(), text.size());
    for (std::size_t i = 0; i < 3 * logCapacity; ++i) {
        text.front() = static_cast<char>(33 + (i % 89));
        log.push(LogLevel::Warning, longMessage);
    }
    const auto snapshot = log.snapshot();
    CHECK(snapshot.count == logCapacity);
    for (std::size_t i = 0; i < logCapacity; ++i) {
        const auto& entry = snapshot.entries[i];
        CHECK(entry.level == LogLevel::Warning);
        CHECK(entry.message.front() == static_cast<char>(33 + ((2 * logCapacity + i) % 89)));
        CHECK(entry.message.back() == '\0' && entry.message[entry.message.size() - 2] == 'x');
    }

    FrameTimeWindow frames;
    CHECK(frames.configure(FrameTimeWindow::kCapacity));
    for (std::size_t i = 0; i < FrameTimeWindow::kCapacity; ++i) CHECK(frames.record(80));
    for (std::size_t i = 0; i < FrameTimeWindow::kCapacity; ++i) CHECK(frames.record(16));
    CHECK(!frames.record(std::numeric_limits<double>::infinity()));
    const auto stats = frames.snapshot();
    CHECK(stats.sample_count == FrameTimeWindow::kCapacity && stats.p99_ms == 16 && stats.over_50_ms == 0);
    frames.clear();
    CHECK(frames.snapshot().sample_count == 0);
    CHECK(frames.record(120) && frames.snapshot().over_100_ms == 1);

    PatchRegistry registry;
    for (std::size_t i = 0; i < PatchRegistry::kCapacity; ++i) {
        const char id[]{'r', static_cast<char>('A' + i / 10), static_cast<char>('0' + i % 10), '\0'};
        CHECK(registry.reserve(0x1000 + i * 16, 8, id, "test") == ClaimResult::Reserved);
    }
    CHECK(registry.reserve(0x1004, 4, "overlap", "other") == ClaimResult::Conflict);
    CHECK(registry.reserve(0x1000, 8, "rA0", "test") == ClaimResult::Duplicate);
    CHECK(registry.reserve(0x10000, 8, "overflow_capacity", "test") == ClaimResult::Full);
    CHECK(registry.size() == PatchRegistry::kCapacity);
    return true;
}

bool exerciseEpoch(Gateway& host, const VcpAbiTableV1& api, std::uint64_t generation,
                   std::uint64_t epoch, VcpAbiSubscriptionV1& stale) {
    std::array<Delivery, clients> deliveries{};
    std::array<VcpAbiSubscriptionV1, clients> tokens{};
    auto request = VcpAbiSubscribeV1{sizeof(VcpAbiSubscribeV1), 0, generation, VCP_ABI_TICK, 1, record, nullptr};
    for (std::size_t i = 0; i < clients; ++i) {
        deliveries[i].epoch = epoch;
        request.consumer = static_cast<std::uint32_t>(i + 1);
        request.userdata = &deliveries[i];
        CHECK(api.subscribe(&request, &tokens[i], sizeof(tokens[i])) == VCP_ABI_OK);
    }
    VcpAbiSubscriptionV1 unchanged{111, 222};
    CHECK(api.subscribe(&request, &unchanged, sizeof(unchanged)) == VCP_ABI_DUPLICATE);
    ++request.consumer;
    CHECK(api.subscribe(&request, &unchanged, sizeof(unchanged)) == VCP_ABI_CAPACITY);
    CHECK(unchanged.generation == 111 && unchanged.serial == 222);
    CHECK(host.retire(generation) == VCP_ABI_BUSY);
    if (stale.serial != 0) CHECK(api.unsubscribe(&stale) == VCP_ABI_STALE);

    Delivery restarted{epoch};
    const VcpAbiSubscribeV1 onReset{sizeof(VcpAbiSubscribeV1), 0, generation,
                                   VCP_ABI_RESTART, 1, record, &restarted};
    VcpAbiSubscriptionV1 resetToken{};
    CHECK(api.subscribe(&onReset, &resetToken, sizeof(resetToken)) == VCP_ABI_OK);
    CHECK(host.publish(generation, VCP_ABI_RESTART, {epoch, 1}) == VCP_ABI_OK);
    CHECK(restarted.valid && restarted.calls == 1 && restarted.lastSequence == 1);
    CHECK(host.publish(generation, VCP_ABI_TICK, {epoch, 1}) == VCP_ABI_OK);
    CHECK(host.publish(generation, VCP_ABI_TICK, {epoch - 1, 2}) == VCP_ABI_INVALID);
    CHECK(host.publish(generation, VCP_ABI_TICK, {epoch, 2}) == VCP_ABI_OK);
    for (const auto& value : deliveries) CHECK(value.valid && value.calls == 2 && value.lastSequence == 2);
    for (const auto& token : tokens) CHECK(api.unsubscribe(&token) == VCP_ABI_OK);
    CHECK(api.unsubscribe(&resetToken) == VCP_ABI_OK);
    stale = tokens.front();
    CHECK(host.publish(generation, VCP_ABI_TICK, {epoch, 3}) == VCP_ABI_OK);
    for (const auto& value : deliveries) CHECK(value.calls == 2);
    return true;
}

bool timeDispatch(Gateway& host, const VcpAbiTableV1& api, std::uint64_t generation,
                  std::uint64_t epoch, double& emptyNs, double& loadedNs) {
    using Clock = std::chrono::steady_clock;
    std::array<Delivery, clients> deliveries{};
    std::array<VcpAbiSubscriptionV1, clients> tokens{};
    std::array<double, batches> empty{}, loaded{};
    std::uint64_t sequence = 3;
    const auto timeBatch = [&] (double& ns) {
        const auto start = Clock::now();
        for (std::uint64_t i = 0; i < framesPerBatch; ++i) {
            CHECK(host.publish(generation, VCP_ABI_TICK, {epoch, ++sequence}) == VCP_ABI_OK);
        }
        ns = std::chrono::duration<double, std::nano>(Clock::now() - start).count() / framesPerBatch;
        return true;
    };
    for (auto& value : empty) CHECK(timeBatch(value));

    for (std::size_t i = 0; i < clients; ++i) {
        deliveries[i].epoch = epoch;
        const VcpAbiSubscribeV1 request{sizeof(VcpAbiSubscribeV1), 0, generation, VCP_ABI_TICK,
                                       static_cast<std::uint32_t>(i + 1), record, &deliveries[i]};
        CHECK(api.subscribe(&request, &tokens[i], sizeof(tokens[i])) == VCP_ABI_OK);
    }
    for (auto& value : loaded) CHECK(timeBatch(value));
    for (const auto& value : deliveries) CHECK(value.valid && value.calls == framesPerBatch * batches);
    for (const auto& token : tokens) CHECK(api.unsubscribe(&token) == VCP_ABI_OK);
    std::sort(empty.begin(), empty.end());
    std::sort(loaded.begin(), loaded.end());
    emptyNs = empty[1];
    loadedNs = loaded[1];
    return true;
}

bool runWindow(Gateway& host, const VcpAbiTableV1& api, std::uint64_t generation, SiteLedger& ledger,
               VcpAbiSubscriptionV1& stale, double& emptyNs, double& loadedNs) {
    Coordinator provider(ledger, generation, 1);
    CHECK(provider.start() == Result::Ok && host.mount(provider) == VCP_ABI_OK);
    for (std::uint64_t epoch = 2; epoch < 2 + epochsPerWindow; ++epoch) {
        CHECK(exerciseBuffers());
        CHECK(exerciseEpoch(host, api, generation, epoch, stale));
    }
    CHECK(timeDispatch(host, api, generation, 1 + epochsPerWindow, emptyNs, loadedNs));
    CHECK(host.retire(generation) == VCP_ABI_OK);
    CHECK(api.unsubscribe(&stale) == VCP_ABI_STALE);
    return true;
}

bool run() {
    VcpAbiTableV1 api{};
    CHECK(VanillaPlus_QueryAbi(VCP_ABI_MAJOR, VCP_ABI_MINOR, &api, sizeof(api)) == VCP_ABI_OK);
    auto& host = gateway();
    const Sites bytes{};
    SiteLedger ledger(bytes, bytes);
    VcpAbiSubscriptionV1 stale{};
    double empty{}, loaded{};
    // Two complete windows of warm-up are excluded from measurement.
    CHECK(runWindow(host, api, 1, ledger, stale, empty, loaded));
    CHECK(runWindow(host, api, 2, ledger, stale, empty, loaded));
#ifdef _WIN32
    endurance::Series resources{};
    CHECK(endurance::measure(resources.front()));
#endif
    std::array<double, endurance::sampleCount - 1> emptyTimes{}, loadedTimes{};
    for (std::size_t i = 0; i < emptyTimes.size(); ++i) {
        CHECK(runWindow(host, api, i + 3, ledger, stale, emptyTimes[i], loadedTimes[i]));
#ifdef _WIN32
        CHECK(endurance::measure(resources[i + 1]));
#endif
    }
    std::cout << "callback_window,empty_ns_per_publish,16_callbacks_ns_per_publish\n";
    for (std::size_t i = 0; i < emptyTimes.size(); ++i) {
        std::cout << (i + 1) << ',' << emptyTimes[i] << ',' << loadedTimes[i] << '\n';
    }
#ifdef _WIN32
    endurance::print("portable", resources);
    CHECK(!endurance::retainedHandles(resources));
    CHECK(!endurance::privateGrowth(resources));
#else
    std::cout << "Windows handle and private commit measurements unavailable on this platform\n";
#endif
    return true;
}

} // namespace

int main() {
    return run() ? 0 : 1;
}

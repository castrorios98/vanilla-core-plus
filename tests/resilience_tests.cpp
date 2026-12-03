#include "compat/coordinator.hpp"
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
    std::uint32_t site{VCP_COMPAT_TICK};
    bool valid{true};
};

void VCP_COMPAT_CALL record(void* context, std::uint32_t site, std::uint64_t epoch,
                            std::uint64_t sequence) noexcept {
    auto& seen = *static_cast<Delivery*>(context);
    if (site != seen.site || epoch != seen.epoch || sequence <= seen.lastSequence) seen.valid = false;
    ++seen.calls;
    seen.lastSequence = sequence;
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

bool exerciseEpoch(Coordinator& provider, std::uint64_t generation,
                   std::uint64_t epoch, VcpCompatToken& stale) {
    std::array<Delivery, clients> deliveries{};
    std::array<VcpCompatToken, clients> tokens{};
    for (std::size_t i = 0; i < clients; ++i) {
        deliveries[i].epoch = epoch;
        CHECK(provider.subscribe(VCP_COMPAT_TICK, static_cast<std::uint32_t>(i + 1),
                                 record, &deliveries[i], tokens[i]) == Result::Ok);
    }
    VcpCompatToken unchanged{111, 222};
    CHECK(provider.subscribe(VCP_COMPAT_TICK, 1, record, &deliveries[0], unchanged) == Result::Rejected);
    CHECK(provider.subscribe(VCP_COMPAT_TICK, static_cast<std::uint32_t>(clients + 1),
                             record, &deliveries[0], unchanged) == Result::Rejected);
    CHECK(unchanged.provider == 111 && unchanged.serial == 222);
    CHECK(provider.close() == Result::Busy);
    if (stale.serial != 0) {
        const auto expected = stale.provider == generation ? Result::Rejected : Result::Invalid;
        CHECK(provider.unsubscribe(stale) == expected);
    }

    Delivery restarted{epoch};
    restarted.site = VCP_COMPAT_RESTART;
    VcpCompatToken resetToken{};
    CHECK(provider.subscribe(VCP_COMPAT_RESTART, 1, record, &restarted, resetToken) == Result::Ok);
    CHECK(provider.publish(VCP_COMPAT_RESTART, {epoch, 1}) == Result::Ok);
    CHECK(restarted.valid && restarted.calls == 1 && restarted.lastSequence == 1);
    CHECK(provider.publish(VCP_COMPAT_TICK, {epoch, 1}) == Result::Ok);
    CHECK(provider.publish(VCP_COMPAT_TICK, {epoch - 1, 2}) == Result::Invalid);
    CHECK(provider.publish(VCP_COMPAT_TICK, {epoch, 2}) == Result::Ok);
    for (const auto& value : deliveries) CHECK(value.valid && value.calls == 2 && value.lastSequence == 2);
    for (const auto& token : tokens) CHECK(provider.unsubscribe(token) == Result::Ok);
    CHECK(provider.unsubscribe(resetToken) == Result::Ok);
    stale = tokens.front();
    CHECK(provider.publish(VCP_COMPAT_TICK, {epoch, 3}) == Result::Ok);
    for (const auto& value : deliveries) CHECK(value.calls == 2);
    return true;
}

bool timeDispatch(Coordinator& provider, std::uint64_t epoch, double& emptyNs, double& loadedNs) {
    using Clock = std::chrono::steady_clock;
    std::array<Delivery, clients> deliveries{};
    std::array<VcpCompatToken, clients> tokens{};
    std::array<double, batches> empty{}, loaded{};
    std::uint64_t sequence = 3;
    const auto timeBatch = [&] (double& ns) {
        const auto start = Clock::now();
        for (std::uint64_t i = 0; i < framesPerBatch; ++i) {
            CHECK(provider.publish(VCP_COMPAT_TICK, {epoch, ++sequence}) == Result::Ok);
        }
        ns = std::chrono::duration<double, std::nano>(Clock::now() - start).count() / framesPerBatch;
        return true;
    };
    for (auto& value : empty) CHECK(timeBatch(value));

    for (std::size_t i = 0; i < clients; ++i) {
        deliveries[i].epoch = epoch;
        CHECK(provider.subscribe(VCP_COMPAT_TICK, static_cast<std::uint32_t>(i + 1),
                                 record, &deliveries[i], tokens[i]) == Result::Ok);
    }
    for (auto& value : loaded) CHECK(timeBatch(value));
    for (const auto& value : deliveries) CHECK(value.valid && value.calls == framesPerBatch * batches);
    for (const auto& token : tokens) CHECK(provider.unsubscribe(token) == Result::Ok);
    std::sort(empty.begin(), empty.end());
    std::sort(loaded.begin(), loaded.end());
    emptyNs = empty[1];
    loadedNs = loaded[1];
    return true;
}

bool runWindow(std::uint64_t generation, SiteLedger& ledger,
               VcpCompatToken& stale, double& emptyNs, double& loadedNs) {
    Coordinator provider(ledger, generation, 1);
    CHECK(provider.start() == Result::Ok);
    for (std::uint64_t epoch = 2; epoch < 2 + epochsPerWindow; ++epoch) {
        CHECK(exerciseBuffers());
        CHECK(exerciseEpoch(provider, generation, epoch, stale));
    }
    CHECK(timeDispatch(provider, 1 + epochsPerWindow, emptyNs, loadedNs));
    CHECK(provider.close() == Result::Ok);
    CHECK(provider.unsubscribe(stale) == Result::NotActive);
    return true;
}

bool run() {
    const Sites bytes{};
    SiteLedger ledger(bytes, bytes);
    VcpCompatToken stale{};
    double empty{}, loaded{};
    // Two complete windows of warm-up are excluded from measurement.
    CHECK(runWindow(1, ledger, stale, empty, loaded));
    CHECK(runWindow(2, ledger, stale, empty, loaded));
#ifdef _WIN32
    endurance::Series resources{};
    CHECK(endurance::measure(resources.front()));
#endif
    std::array<double, endurance::sampleCount - 1> emptyTimes{}, loadedTimes{};
    for (std::size_t i = 0; i < emptyTimes.size(); ++i) {
        CHECK(runWindow(i + 3, ledger, stale, emptyTimes[i], loadedTimes[i]));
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

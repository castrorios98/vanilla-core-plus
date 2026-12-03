#include "coordinator.hpp"

#include <cstdlib>
#include <iostream>

namespace {

using namespace vcp;
using namespace vcp::compat;
#define CHECK(condition) do { if (!(condition)) { std::cerr << "Line " << __LINE__ \
    << ": " << #condition << '\n'; return EXIT_FAILURE; } } while (false)

struct Trace {
    std::array<std::uint32_t, 8> order{};
    std::size_t count{};
};
struct Consumer {
    Trace& trace;
    std::uint32_t owner;
};

void VCP_COMPAT_CALL record(void* context, std::uint32_t, std::uint64_t,
                            std::uint64_t) noexcept {
    const auto& consumer = *static_cast<const Consumer*>(context);
    auto& trace = consumer.trace;
    if (trace.count < trace.order.size()) trace.order[trace.count] = consumer.owner;
    ++trace.count;
}

void legacyNotify(void* context, Tick tick) noexcept {
    record(context, VCP_COMPAT_TICK, tick.epoch, tick.sequence);
}

struct Reentrant {
    Coordinator& coordinator;
    VcpCompatToken token{};
    Result remove = Result::Invalid;
    Result publish = Result::Invalid;
    Result close = Result::Invalid;
};

void VCP_COMPAT_CALL reenter(void* context, std::uint32_t, std::uint64_t,
                             std::uint64_t) noexcept {
    auto& probe = *static_cast<Reentrant*>(context);
    probe.remove = probe.coordinator.unsubscribe(probe.token);
    probe.publish = probe.coordinator.publish(VCP_COMPAT_RADAR_MAP, {1, 1});
    probe.close = probe.coordinator.close();
}

} // namespace

int main() {
    const Sites expected{};
    auto observed = expected;
    SiteLedger ledger(observed, expected);
    Coordinator provider(ledger, 1, 1), rival(ledger, 2, 1);
    CHECK(discover(nullptr) == Discovery::Absent);
    CHECK(provider.start() == Result::Ok);
    CHECK(rival.start() == Result::Conflict);

    Trace trace;
    Consumer high{trace, 20}, low{trace, 10};
    TickBroker legacy(7);
    Subscription legacyHigh{}, legacyLow{};
    CHECK(legacy.subscribe(20, legacyNotify, &high, legacyHigh) == TickResult::Ok);
    CHECK(legacy.subscribe(10, legacyNotify, &low, legacyLow) == TickResult::Ok);
    CHECK(legacy.dispatch({1, 1}) == TickResult::Ok);
    CHECK(trace.count == 2 && trace.order[0] == 20 && trace.order[1] == 10);
    CHECK(legacy.unsubscribe(legacyHigh) == TickResult::Ok);
    CHECK(legacy.unsubscribe(legacyLow) == TickResult::Ok && legacy.close() == TickResult::Ok);
    trace = {};
    VcpCompatToken highToken{}, lowToken{}, otherSite{};
    CHECK(provider.subscribe(VCP_COMPAT_TICK, 20, record, &high, highToken) == Result::Ok);
    CHECK(provider.subscribe(VCP_COMPAT_TICK, 10, record, &low, lowToken) == Result::Ok);
    CHECK(provider.subscribe(VCP_COMPAT_RADAR_MAP, 10, record, &low, otherSite) == Result::Ok);
    CHECK(otherSite.serial != lowToken.serial && lowToken.serial != highToken.serial);
    VcpCompatToken untouched{8, 9};
    CHECK(provider.subscribe(VCP_COMPAT_TICK, 10, record, &low, untouched) ==
          Result::Rejected);
    CHECK(untouched.provider == 8 && untouched.serial == 9);
    CHECK(provider.subscribe(VCP_COMPAT_SITE_COUNT, 1, record, &low, untouched) ==
          Result::Invalid);
    Reentrant probe{provider};
    CHECK(provider.subscribe(VCP_COMPAT_TICK, 30, reenter, &probe, probe.token) == Result::Ok);
    CHECK(provider.close() == Result::Busy);
    Result wrongThread = Result::Invalid;
    std::thread worker([&] { wrongThread = provider.unsubscribe(highToken); });
    worker.join();
    CHECK(wrongThread == Result::WrongThread);

    CHECK(provider.publish(VCP_COMPAT_TICK, {1, 1}) == Result::Ok);
    CHECK(trace.count == 2 && trace.order[0] == 10 && trace.order[1] == 20);
    CHECK(probe.remove == Result::Busy && probe.publish == Result::Busy &&
          probe.close == Result::Busy);
    CHECK(provider.publish(VCP_COMPAT_TICK, {1, 1}) == Result::Rejected);
    CHECK(provider.unsubscribe(probe.token) == Result::Ok);
    CHECK(provider.publish(VCP_COMPAT_RADAR_MAP, {1, 1}) == Result::Ok);
    CHECK(trace.count == 3);
    CHECK(provider.publish(VCP_COMPAT_RADAR_MINIMAP, {1, 1}) == Result::Ok);
    CHECK(trace.count == 3);
    CHECK(provider.publish(VCP_COMPAT_RESTART, {2, 0}) == Result::Rejected);
    CHECK(provider.publish(VCP_COMPAT_TICK, {2, 1}) == Result::Invalid);
    CHECK(provider.publish(VCP_COMPAT_RESTART, {2, 1}) == Result::Ok);
    CHECK(provider.publish(VCP_COMPAT_RESTART, {2, 2}) == Result::Invalid);
    CHECK(provider.publish(VCP_COMPAT_TICK, {1, 2}) == Result::Invalid);
    CHECK(provider.publish(VCP_COMPAT_TICK, {2, 1}) == Result::Ok);
    CHECK(trace.count == 5);

    observed[VCP_COMPAT_RADAR_MINIMAP][2] = 0x42;
    const auto foreign = observed;
    CHECK(provider.publish(VCP_COMPAT_TICK, {2, 2}) == Result::Conflict);
    CHECK(trace.count == 5);
    CHECK(provider.subscribe(VCP_COMPAT_RADAR_MINIMAP, 10, record, &low, untouched) ==
          Result::Conflict);
    observed = expected;
    CHECK(provider.publish(VCP_COMPAT_TICK, {2, 2}) == Result::Conflict);
    observed = foreign;
    CHECK(provider.unsubscribe(highToken) == Result::Ok);
    CHECK(provider.unsubscribe(lowToken) == Result::Ok);
    CHECK(provider.unsubscribe(otherSite) == Result::Ok);
    CHECK(provider.close() == Result::Ok && observed == foreign);
    CHECK(rival.start() == Result::Conflict);
    observed = expected;
    CHECK(rival.start() == Result::Ok);
    CHECK(rival.unsubscribe(highToken) == Result::Invalid);
    CHECK(rival.close() == Result::Ok);
    Coordinator stale(ledger, 1, 1);
    CHECK(stale.start() == Result::Conflict);
    CHECK(provider.start() == Result::Invalid);
    constexpr std::uint32_t subset = (1u << VCP_COMPAT_TICK) | (1u << VCP_COMPAT_RESTART);
    Coordinator invalid(ledger, 3, 1, 0), limited(ledger, 3, 1, subset);
    CHECK(invalid.start() == Result::Invalid);
    CHECK(limited.start() == Result::Ok);
    VcpCompatToken token{};
    CHECK(limited.subscribe(VCP_COMPAT_RADAR_MAP, 10, record, &low, token) == Result::Invalid);
    CHECK(limited.publish(VCP_COMPAT_RADAR_MAP, {1, 1}) == Result::Invalid);
    CHECK(limited.subscribe(VCP_COMPAT_TICK, 10, record, &low, token) == Result::Ok);
    CHECK(limited.unsubscribe(token) == Result::Ok && limited.close() == Result::Ok);
    std::cout << "Ordering, ownership, foreign bytes, epoch and safe detach passed\n";
}

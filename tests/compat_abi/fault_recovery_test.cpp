#include "gateway.hpp"

#include <array>
#include <cstdlib>
#include <iostream>

namespace {

using namespace vcp::compat;
using namespace vcp::compat::abi;

#define CHECK(condition) do { if (!(condition)) { std::cerr << "Line " << __LINE__ \
    << ": " << #condition << '\n'; return false; } } while (false)

using Deliveries = std::array<unsigned, VCP_ABI_SITE_COUNT>;

void VCP_ABI_CALL count(void* userdata, const VcpAbiEventV1* event) noexcept {
    auto& deliveries = *static_cast<Deliveries*>(userdata);
    if (event->site < deliveries.size()) ++deliveries[event->site];
}

VcpAbiSubscribeV1 request(uint64_t generation, uint32_t site, uint32_t consumer,
                          Deliveries& deliveries) noexcept {
    return {sizeof(VcpAbiSubscribeV1), 0, generation, site, consumer, count, &deliveries};
}

bool registrationAndTokenReuse(const VcpAbiTableV1& api) {
    auto& host = gateway();
    const Sites bytes{};
    SiteLedger ledger(bytes, bytes);
    Coordinator first(ledger, 1, 1);
    CHECK(first.start() == Result::Ok && host.mount(first) == VCP_ABI_OK);

    Deliveries original{};
    auto valid = request(1, VCP_ABI_TICK, 1, original);
    VcpAbiSubscriptionV1 untouched{77, 99};
    CHECK(api.subscribe(nullptr, &untouched, sizeof(untouched)) == VCP_ABI_INVALID);
    CHECK(api.subscribe(&valid, nullptr, sizeof(untouched)) == VCP_ABI_INVALID);

    std::array bad{valid, valid, valid, valid};
    bad[0].generation = 0;
    bad[1].consumer = 0;
    bad[2].callback = nullptr;
    bad[3].site = VCP_ABI_SITE_COUNT;
    for (const auto& entry : bad) {
        CHECK(api.subscribe(&entry, &untouched, sizeof(untouched)) == VCP_ABI_INVALID);
        CHECK(untouched.generation == 77 && untouched.serial == 99);
    }

    std::array<VcpAbiSubscriptionV1, vcp::TickBroker::capacity> tokens{};
    for (auto& token : tokens) {
        CHECK(api.subscribe(&valid, &token, sizeof(token)) == VCP_ABI_OK);
        ++valid.consumer;
    }
    CHECK(api.subscribe(&valid, &untouched, sizeof(untouched)) == VCP_ABI_CAPACITY);
    CHECK(untouched.generation == 77 && untouched.serial == 99);
    auto radar = request(1, VCP_ABI_RADAR_MAP, 1, original);
    VcpAbiSubscriptionV1 radarToken{};
    CHECK(api.subscribe(&radar, &radarToken, sizeof(radarToken)) == VCP_ABI_OK);

    const auto released = tokens.front();
    CHECK(api.unsubscribe(&released) == VCP_ABI_OK);
    Deliveries reused{};
    valid = request(1, VCP_ABI_TICK, 1, reused);
    auto& reissued = tokens.front();
    CHECK(api.subscribe(&valid, &reissued, sizeof(reissued)) == VCP_ABI_OK);
    CHECK(reissued.generation == released.generation && reissued.serial != released.serial);
    CHECK(api.unsubscribe(&released) == VCP_ABI_STALE);
    CHECK(host.publish(1, VCP_ABI_TICK, {1, 1}) == VCP_ABI_OK);
    CHECK(original[VCP_ABI_TICK] == tokens.size() - 1 && reused[VCP_ABI_TICK] == 1);
    CHECK(host.publish(1, VCP_ABI_RADAR_MAP, {1, 1}) == VCP_ABI_OK && original[VCP_ABI_RADAR_MAP] == 1);

    for (const auto& token : tokens) CHECK(api.unsubscribe(&token) == VCP_ABI_OK);
    CHECK(api.unsubscribe(&radarToken) == VCP_ABI_OK && host.retire(1) == VCP_ABI_OK);

    Coordinator replacement(ledger, 2, 1);
    CHECK(replacement.start() == Result::Ok && host.mount(replacement) == VCP_ABI_OK);
    valid.generation = 2;
    VcpAbiSubscriptionV1 next{};
    CHECK(api.subscribe(&valid, &next, sizeof(next)) == VCP_ABI_OK);
    CHECK(next.generation != released.generation && next.serial == released.serial);
    CHECK(api.unsubscribe(&released) == VCP_ABI_STALE);
    CHECK(host.publish(2, VCP_ABI_TICK, {1, 1}) == VCP_ABI_OK && reused[VCP_ABI_TICK] == 2);
    CHECK(api.unsubscribe(&next) == VCP_ABI_OK && host.retire(2) == VCP_ABI_OK);
    std::cout << "Invalid registrations preserve capacity; stale tokens preserve live subscriptions\n";
    return true;
}

bool recoverInterruptedRestart(const VcpAbiTableV1& api) {
    auto& host = gateway();
    const Sites bytes{};
    SiteLedger ledger(bytes, bytes), otherLedger(bytes, bytes);
    Coordinator provider(ledger, 3, 1), rival(otherLedger, 4, 1);
    CHECK(provider.start() == Result::Ok && host.mount(provider) == VCP_ABI_OK);

    Deliveries leaving{}, staying{};
    constexpr std::array<uint32_t, 2> sites{VCP_ABI_TICK, VCP_ABI_RESTART};
    std::array<VcpAbiSubscriptionV1, sites.size()> departing{}, remaining{};
    for (std::size_t i = 0; i < sites.size(); ++i) {
        const auto first = request(3, sites[i], VCP_ABI_PROJECT_TRAFFIC_AI, leaving);
        const auto second = request(3, sites[i], VCP_ABI_PROJECT_GAS_STATION, staying);
        CHECK(api.subscribe(&first, &departing[i], sizeof(departing[i])) == VCP_ABI_OK);
        CHECK(api.subscribe(&second, &remaining[i], sizeof(remaining[i])) == VCP_ABI_OK);
    }
    CHECK(host.publish(3, VCP_ABI_TICK, {1, 1}) == VCP_ABI_OK);
    CHECK(leaving[VCP_ABI_TICK] == 1 && staying[VCP_ABI_TICK] == 1);
    CHECK(rival.start() == Result::Ok && host.mount(rival, VCP_ABI_PROJECT_GPS) == VCP_ABI_OK);
    CHECK(host.publish(3, VCP_ABI_RESTART, {2, 1}) == VCP_ABI_AMBIGUOUS);
    CHECK(leaving[VCP_ABI_RESTART] == 0 && staying[VCP_ABI_RESTART] == 0);

    for (const auto& token : departing) CHECK(api.unsubscribe(&token) == VCP_ABI_OK);
    CHECK(host.retire(3) == VCP_ABI_BUSY);
    CHECK(host.retire(4) == VCP_ABI_OK);
    CHECK(host.publish(3, VCP_ABI_TICK, {2, 1}) == VCP_ABI_INVALID);
    CHECK(host.publish(3, VCP_ABI_TICK, {1, 2}) == VCP_ABI_OK && staying[VCP_ABI_TICK] == 2);
    CHECK(host.publish(3, VCP_ABI_RESTART, {2, 1}) == VCP_ABI_OK && staying[VCP_ABI_RESTART] == 1);
    CHECK(host.publish(3, VCP_ABI_TICK, {1, 3}) == VCP_ABI_INVALID);
    CHECK(host.publish(3, VCP_ABI_TICK, {2, 1}) == VCP_ABI_OK && staying[VCP_ABI_TICK] == 3);
    CHECK(leaving[VCP_ABI_TICK] == 1 && leaving[VCP_ABI_RESTART] == 0);

    for (const auto& token : remaining) CHECK(api.unsubscribe(&token) == VCP_ABI_OK);
    CHECK(host.retire(3) == VCP_ABI_OK);
    std::cout << "Ambiguity allows cooperative disconnect and preserves the epoch until restart succeeds\n";
    return true;
}

} // namespace

int main() {
    VcpAbiTableV1 api{};
    const auto status = VanillaPlus_QueryAbi(VCP_ABI_MAJOR, VCP_ABI_MINOR, &api, sizeof(api));
    return status == VCP_ABI_OK && registrationAndTokenReuse(api) && recoverInterruptedRestart(api)
        ? EXIT_SUCCESS : EXIT_FAILURE;
}

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "traffic_path.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

namespace {

int checks{};
int failures{};
void check(bool passed, const char* expression, int line) noexcept {
    ++checks;
    if (!passed) {
        ++failures;
        std::printf("FAIL line %d: %s\n", line, expression);
    }
}
#define CHECK(expr) check((expr), #expr, __LINE__)

template<class Fn>
Fn load_symbol(HMODULE module, const char* name) noexcept {
    const auto address = GetProcAddress(module, name);
    Fn function{};
    static_assert(sizeof(address) == sizeof(function));
    std::memcpy(&function, &address, sizeof(function));
    return function;
}

VcpCoopGrant grant(uint64_t generation, uint64_t publisher = 10) noexcept {
    return {100, 200, generation, 300, 400, publisher,
            VCP_ABI_PROJECT_TRAFFIC_AI, VCP_COOP_ALL_ROUTES};
}

struct Tape {
    std::array<VcpCoopEvent, 16> events{};
    unsigned count{};
    unsigned overflow{};
    bool tryReentry{};
    const VcpCoopApi* api{};
    VcpCoopLease lease{};
    std::array<VcpAbiResult, 3> results{};
};

void VCP_ABI_CALL record(void* context, const VcpCoopEvent* event) noexcept {
    auto& tape = *static_cast<Tape*>(context);
    if (tape.count < tape.events.size()) tape.events[tape.count++] = *event;
    else ++tape.overflow;
    if (tape.tryReentry) {
        tape.results = {tape.api->tick(tape.lease, event->frame + 1),
                        tape.api->revoke(tape.lease), tape.api->detach(tape.lease)};
    }
}

void VCP_ABI_CALL throw_on_event(void* context, const VcpCoopEvent*) {
    ++*static_cast<unsigned*>(context);
    throw 1;
}

struct Samples {
    uint64_t count{};
    uint64_t last{};
};

void sample(void* context, uint64_t frame) noexcept {
    auto& log = *static_cast<Samples*>(context);
    ++log.count;
    log.last = frame;
}

VcpCoopLink request(VcpCoopGrant g, Tape& tape) noexcept {
    return {sizeof(VcpCoopLink), 0, g, record, &tape};
}

bool is_event(const VcpCoopEvent& e, uint32_t kind, uint64_t generation,
              uint64_t epoch, uint64_t sequence, uint64_t frame) noexcept {
    return e.struct_size == sizeof(e) && e.kind == kind && e.generation == generation &&
           e.epoch == epoch && e.sequence == sequence && e.frame == frame;
}

void test_abi(VcpCoopQueryFn query, VcpCoopFixtureConfigureFn configure, VcpCoopApi& api) {
    struct Output {
        VcpCoopApi api{};
        uint32_t canary{0xfeed1234};
    } guarded;
    CHECK(query(1, 0, nullptr, sizeof(api)) == VCP_ABI_INVALID);
    CHECK(query(1, 0, &guarded.api, sizeof(api) - 1) == VCP_ABI_BUFFER_TOO_SMALL);
    CHECK(query(2, 0, &guarded.api, sizeof(api)) == VCP_ABI_VERSION);
    CHECK(query(1, 1, &guarded.api, sizeof(api)) == VCP_ABI_VERSION);
    CHECK(guarded.api.struct_size == 0 && guarded.api.link == nullptr);
    CHECK(query(1, 0, &guarded.api, sizeof(guarded)) == VCP_ABI_OK);
    CHECK(guarded.canary == 0xfeed1234 && guarded.api.struct_size == sizeof(api) &&
          guarded.api.major == 1 && guarded.api.minor == 0 && guarded.api.reserved == 0);
    api = guarded.api;
    if (!api.link) return;

    Tape tooEarly;
    auto early = request(grant(1), tooEarly);
    VcpCoopLease earlyLease{};
    VcpAbiResult earlyCode{};
    std::thread earlyThread([&] { earlyCode = api.link(&early, sizeof(early), &earlyLease, sizeof(earlyLease)); });
    earlyThread.join();
    CHECK(earlyCode == VCP_ABI_REJECTED && earlyLease.generation == 0);

    Samples fallback;
    TrafficPath independent(sample, &fallback);
    CHECK(independent.connect(nullptr, grant(1)) == VCP_ABI_ABSENT);
    CHECK(independent.post_process(1) == VCP_ABI_OK && fallback.count == 1);
    CHECK(independent.connect(query, grant(1)) == VCP_ABI_REJECTED);
    CHECK(independent.post_process(1) == VCP_ABI_DUPLICATE);
    CHECK(independent.post_process(2) == VCP_ABI_OK && fallback.count == 2);

    const std::array grants{grant(1), grant(2), grant(2, 20), grant(3), grant(4), grant(5)};
    const std::array repeated{grant(1), grant(1)};
    std::array bad{grant(1)};
    bad[0].project = VCP_ABI_PROJECT_GPS;
    CHECK(configure(nullptr, 1) == VCP_ABI_INVALID);
    CHECK(configure(grants.data(), 9) == VCP_ABI_INVALID);
    CHECK(configure(bad.data(), static_cast<uint32_t>(bad.size())) == VCP_ABI_REJECTED);
    CHECK(configure(repeated.data(), static_cast<uint32_t>(repeated.size())) == VCP_ABI_DUPLICATE);
    CHECK(configure(grants.data(), static_cast<uint32_t>(grants.size())) == VCP_ABI_OK);
    CHECK(configure(grants.data(), 1) == VCP_ABI_BUSY);
}

VcpCoopLease test_wire(const VcpCoopApi& api) {
    Tape tape;
    const auto first = request(grant(1), tape);
    VcpCoopLease lease{91, 92};
    CHECK(api.link(nullptr, sizeof(first), &lease, sizeof(lease)) == VCP_ABI_INVALID);
    CHECK(api.link(&first, sizeof(first), nullptr, sizeof(lease)) == VCP_ABI_INVALID);
    CHECK(api.link(&first, sizeof(first) - 1, &lease, sizeof(lease)) == VCP_ABI_BUFFER_TOO_SMALL);
    CHECK(api.link(&first, sizeof(first), &lease, sizeof(lease) - 1) == VCP_ABI_BUFFER_TOO_SMALL);
    CHECK(api.link(&first, sizeof(first) + 1, &lease, sizeof(lease)) == VCP_ABI_INVALID);
    CHECK(lease.generation == 91 && lease.publisher == 92);
    CHECK(api.link(&first, sizeof(first), &lease, sizeof(lease)) == VCP_ABI_OK);
    CHECK(lease.generation == 1 && lease.publisher == 10);
    tape.api = &api;
    tape.lease = lease;

    auto malformed = first;
    malformed.reserved = 1;
    VcpCoopLease unused{91, 92};
    CHECK(api.link(&malformed, sizeof(malformed), &unused, sizeof(unused)) == VCP_ABI_INVALID);
    malformed = first;
    malformed.struct_size = 0;
    CHECK(api.link(&malformed, sizeof(malformed), &unused, sizeof(unused)) == VCP_ABI_INVALID);
    malformed = first;
    malformed.callback = nullptr;
    CHECK(api.link(&malformed, sizeof(malformed), &unused, sizeof(unused)) == VCP_ABI_INVALID);

    for (auto field : {&VcpCoopGrant::instance, &VcpCoopGrant::profile, &VcpCoopGrant::revision,
                       &VcpCoopGrant::chain, &VcpCoopGrant::publisher}) {
        auto changed = first;
        ++(changed.grant.*field);
        CHECK(api.link(&changed, sizeof(changed), &unused, sizeof(unused)) == VCP_ABI_REJECTED);
    }
    auto wrong = first;
    wrong.grant.project = VCP_ABI_PROJECT_CORE_PLUS;
    CHECK(api.link(&wrong, sizeof(wrong), &unused, sizeof(unused)) == VCP_ABI_REJECTED);
    wrong = first;
    wrong.grant.coverage &= ~1u;
    CHECK(api.link(&wrong, sizeof(wrong), &unused, sizeof(unused)) == VCP_ABI_REJECTED);
    const auto later = request(grant(2), tape);
    CHECK(api.link(&later, sizeof(later), &unused, sizeof(unused)) == VCP_ABI_BUSY);
    CHECK(api.link(&first, sizeof(first), &unused, sizeof(unused)) == VCP_ABI_DUPLICATE);
    CHECK(unused.generation == 91 && unused.publisher == 92);

    std::array<VcpAbiResult, 4> wrongThread{};
    std::thread other([&] {
        wrongThread = {api.tick(lease, 20), api.restart_notice(lease), api.revoke(lease),
                       api.link(&first, sizeof(first), &unused, sizeof(unused))};
    });
    other.join();
    for (auto code : wrongThread) CHECK(code == VCP_ABI_WRONG_THREAD);
    CHECK(api.tick({lease.generation, lease.publisher + 1}, 1) == VCP_ABI_STALE);
    CHECK(api.tick({}, 1) == VCP_ABI_INVALID);
    CHECK(api.tick(lease, 0) == VCP_ABI_INVALID);
    CHECK(api.tick(lease, UINT64_MAX) == VCP_ABI_INVALID);
    CHECK(api.detach(lease) == VCP_ABI_BUSY);
    CHECK(api.observe(lease, 200, 300, 400) == VCP_ABI_OK);
    CHECK(api.tick(lease, 1) == VCP_ABI_REJECTED && tape.count == 0);
    CHECK(api.world_usable(lease) == VCP_ABI_OK);
    tape.tryReentry = true;
    CHECK(api.tick(lease, 1) == VCP_ABI_OK && tape.count == 2);
    for (auto code : tape.results) CHECK(code == VCP_ABI_BUSY);
    tape.tryReentry = false;
    CHECK(is_event(tape.events[0], VCP_COOP_SESSION_START, 1, 1, 1, 1));
    CHECK(is_event(tape.events[1], VCP_COOP_TICK, 1, 1, 2, 1));
    CHECK(api.tick(lease, 1) == VCP_ABI_DUPLICATE);
    CHECK(api.tick(lease, 2) == VCP_ABI_OK && tape.count == 3);
    CHECK(api.tick(lease, 1) == VCP_ABI_STALE && tape.count == 3);

    CHECK(api.restart_notice(lease) == VCP_ABI_OK);
    CHECK(api.tick(lease, 3) == VCP_ABI_REJECTED);
    CHECK(api.restart_notice(lease) == VCP_ABI_OK && tape.count == 3);
    CHECK(api.world_usable(lease) == VCP_ABI_OK);
    CHECK(api.tick(lease, 3) == VCP_ABI_OK && tape.count == 5);
    CHECK(is_event(tape.events[3], VCP_COOP_RESTART, 1, 2, 4, 3));
    CHECK(is_event(tape.events[4], VCP_COOP_TICK, 1, 2, 5, 3));
    CHECK(api.observe(lease, 200, 300, 401) == VCP_ABI_REJECTED);
    CHECK(api.tick(lease, 4) == VCP_ABI_STALE && tape.count == 5 && tape.overflow == 0);
    CHECK(api.link(&later, sizeof(later), &unused, sizeof(unused)) == VCP_ABI_BUSY);
    CHECK(api.revoke(lease) == VCP_ABI_OK);
    CHECK(api.detach(lease) == VCP_ABI_OK);
    CHECK(api.detach(lease) == VCP_ABI_STALE);
    CHECK(api.link(&first, sizeof(first), &unused, sizeof(unused)) == VCP_ABI_REJECTED);
    return lease;
}

void test_conflict_and_failure(const VcpCoopApi& api, VcpCoopLease stale) {
    Tape tape;
    VcpCoopLease lease{};
    const auto next = request(grant(2), tape);
    CHECK(api.link(&next, sizeof(next), &lease, sizeof(lease)) == VCP_ABI_OK);
    CHECK(api.revoke(stale) == VCP_ABI_STALE);
    CHECK(api.detach(stale) == VCP_ABI_STALE);
    CHECK(api.world_usable(lease) == VCP_ABI_OK);
    CHECK(api.tick(lease, 3) == VCP_ABI_DUPLICATE);
    CHECK(api.tick(lease, 4) == VCP_ABI_OK && tape.count == 2);
    const auto conflict = request(grant(2, 20), tape);
    VcpCoopLease unused{};
    CHECK(api.link(&conflict, sizeof(conflict), &unused, sizeof(unused)) == VCP_ABI_CONFLICT);
    CHECK(unused.generation == 0 && unused.publisher == 0);
    CHECK(api.restart_notice(lease) == VCP_ABI_STALE);
    CHECK(api.tick(lease, 5) == VCP_ABI_STALE && tape.count == 2);
    CHECK(api.detach(lease) == VCP_ABI_OK);

    unsigned badCalls = 0;
    const VcpCoopLink bad{sizeof(bad), 0, grant(3), throw_on_event, &badCalls};
    CHECK(api.link(&bad, sizeof(bad), &lease, sizeof(lease)) == VCP_ABI_OK);
    CHECK(api.world_usable(lease) == VCP_ABI_OK);
    CHECK(api.tick(lease, 5) == VCP_ABI_REJECTED && badCalls == 1);
    CHECK(api.tick(lease, 6) == VCP_ABI_STALE && badCalls == 1);
    CHECK(api.detach(lease) == VCP_ABI_OK);
}

void test_fallback(VcpCoopQueryFn query) {
    Samples calls;
    TrafficPath traffic(sample, &calls);
    CHECK(traffic.post_process(6) == VCP_ABI_OK && calls.count == 1);
    CHECK(traffic.connect(query, grant(4)) == VCP_ABI_OK);
    CHECK(traffic.post_process(6) == VCP_ABI_DUPLICATE && calls.count == 1);
    CHECK(traffic.post_process(7) == VCP_ABI_REJECTED && calls.count == 1);
    CHECK(traffic.world_usable() == VCP_ABI_OK);
    CHECK(traffic.post_process(7) == VCP_ABI_OK && calls.count == 2 && calls.last == 7);
    CHECK(traffic.post_process(7) == VCP_ABI_DUPLICATE && calls.count == 2);
    CHECK(traffic.restart_notice() == VCP_ABI_OK);
    CHECK(traffic.restart_notice() == VCP_ABI_OK);
    CHECK(traffic.post_process(8) == VCP_ABI_REJECTED && calls.count == 2);
    CHECK(traffic.world_usable() == VCP_ABI_OK);
    CHECK(traffic.post_process(8) == VCP_ABI_OK && calls.count == 3 && calls.last == 8);
    CHECK(traffic.finish_retirement() == VCP_ABI_BUSY);
    CHECK(traffic.observe(200, 300, 400) == VCP_ABI_OK);
    CHECK(traffic.observe(200, 301, 400) == VCP_ABI_REJECTED);
    CHECK(traffic.post_process(9) == VCP_ABI_STALE && calls.count == 3);
    CHECK(traffic.start_retirement() == VCP_ABI_OK);
    CHECK(traffic.finish_retirement() == VCP_ABI_OK);
    CHECK(traffic.post_process(8) == VCP_ABI_DUPLICATE && calls.count == 3);
    CHECK(traffic.post_process(9) == VCP_ABI_OK && calls.count == 4 && calls.last == 9);
    CHECK(traffic.connect(query, grant(4)) == VCP_ABI_REJECTED);
    CHECK(traffic.post_process(10) == VCP_ABI_OK && calls.count == 5);
}

void benchmark(VcpCoopQueryFn query) {
    using Clock = std::chrono::steady_clock;
    constexpr unsigned iterations = 40000;
    constexpr unsigned windows = 7;
    for (bool linked : {false, true}) {
        Samples calls;
        TrafficPath traffic(sample, &calls);
        if (linked) {
            CHECK(traffic.connect(query, grant(5)) == VCP_ABI_OK);
            CHECK(traffic.world_usable() == VCP_ABI_OK);
        }
        uint64_t frame = 1000;
        CHECK(traffic.post_process(frame) == VCP_ABI_OK);
        std::array<double, windows> ns{};
        for (auto& timing : ns) {
            const auto start = Clock::now();
            bool passed = true;
            for (unsigned i = 0; i < iterations; ++i) {
                passed &= traffic.post_process(++frame) == VCP_ABI_OK;
            }
            timing = std::chrono::duration<double, std::nano>(Clock::now() - start).count() / iterations;
            CHECK(passed);
        }
        CHECK(calls.count == 1 + windows * iterations && calls.last == frame);
        std::sort(ns.begin(), ns.end());
        std::printf("%s: %.1f ns/op median, %.1f worst window (%u x %u)\n",
                    linked ? "linked" : "autonomous", ns[ns.size() / 2], ns.back(), windows, iterations);
        if (linked) {
            CHECK(traffic.start_retirement() == VCP_ABI_OK);
            CHECK(traffic.finish_retirement() == VCP_ABI_OK);
        }
    }
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 2;
    const auto module = LoadLibraryExW(argv[1], nullptr,
                                       LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!module) {
        std::printf("Could not load fixture (%lu)\n", GetLastError());
        return 2;
    }
    const auto query = load_symbol<VcpCoopQueryFn>(module, VCP_COOP_QUERY_SYMBOL);
    const auto configure = load_symbol<VcpCoopFixtureConfigureFn>(module, VCP_COOP_FIXTURE_CONFIGURE_SYMBOL);
    if (!query || !configure) return 2;

    VcpCoopApi api{};
    test_abi(query, configure, api);
    if (failures) return 1;
    const auto stale = test_wire(api);
    if (failures) return 1;
    test_conflict_and_failure(api, stale);
    if (failures) return 1;
    test_fallback(query);
    if (failures) return 1;
    benchmark(query);
    CHECK(FreeLibrary(module) != 0);
    std::printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}

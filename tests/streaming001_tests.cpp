// STREAM-001 — bounded streaming scheduler tests.
//
// Portable and deterministic: no disk, no game memory, no hook. Checks stay
// active under NDEBUG; the harness proves it at startup.

#include "vcp/streaming_scheduler.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>

namespace {

int g_checks = 0;
int g_failures = 0;
int g_suite_failures = 0;

#define VCP_CK(expression)                                                     \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(expression)) {                                                   \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": "      \
                      << #expression << '\n';                                  \
            ++g_failures;                                                      \
            ++g_suite_failures;                                                \
        }                                                                      \
    } while (false)

bool harnessCountsFalseCondition() {
    int local_failures = 0;
#define LOCAL_CK(expression)                                                   \
    do {                                                                       \
        if (!(expression)) {                                                   \
            ++local_failures;                                                  \
        }                                                                      \
    } while (false)
    LOCAL_CK(false);
#undef LOCAL_CK
    return local_failures == 1;
}

vcp::StreamingRequest request(std::uint32_t id, std::uint32_t distance_cm,
                              std::uint64_t bytes) {
    return vcp::StreamingRequest{id, distance_cm, bytes};
}

void suiteE01Configuration() {
    vcp::StreamingScheduler scheduler;
    VCP_CK(!scheduler.configure(vcp::StreamingSchedulerConfig{0, 2000, 75}));
    VCP_CK(!scheduler.configure(vcp::StreamingSchedulerConfig{33, 2000, 75}));
    VCP_CK(!scheduler.configure(vcp::StreamingSchedulerConfig{4, 99, 75}));
    VCP_CK(!scheduler.configure(vcp::StreamingSchedulerConfig{4, 20001, 75}));
    VCP_CK(!scheduler.configure(vcp::StreamingSchedulerConfig{4, 2000, 49}));
    VCP_CK(!scheduler.configure(vcp::StreamingSchedulerConfig{4, 2000, 96}));
    VCP_CK(!scheduler.configured());

    // Unconfigured schedulers do nothing.
    VCP_CK(!scheduler.enqueue(request(1, 10, 5)));
    vcp::StreamingRequest out{};
    scheduler.beginFrame(0);
    VCP_CK(!scheduler.next(0, out));
    VCP_CK(!scheduler.noteLoaded(1, 10, 5, false));

    VCP_CK(scheduler.configure(vcp::StreamingSchedulerConfig{}));
    VCP_CK(scheduler.configured());
    VCP_CK(scheduler.config().requests_per_frame == 4);
    VCP_CK(scheduler.queued() == 0);
}

void suiteE02QueueAndDuplicates() {
    vcp::StreamingScheduler scheduler;
    VCP_CK(scheduler.configure(vcp::StreamingSchedulerConfig{32, 20000, 75}));

    for (std::uint32_t id = 0; id < vcp::StreamingScheduler::kQueueCapacity; ++id) {
        VCP_CK(scheduler.enqueue(request(id, 100, 10)));
    }
    VCP_CK(scheduler.queued() == vcp::StreamingScheduler::kQueueCapacity);
    VCP_CK(!scheduler.enqueue(request(999, 100, 10)));
    VCP_CK(scheduler.stats().queue_full == 1);

    // Duplicates are refused, not double-queued.
    VCP_CK(!scheduler.enqueue(request(0, 100, 10)));
    VCP_CK(scheduler.stats().duplicates == 1);
    VCP_CK(scheduler.queued() == vcp::StreamingScheduler::kQueueCapacity);

    // A resident id is also a duplicate.
    vcp::StreamingScheduler other;
    VCP_CK(other.configure(vcp::StreamingSchedulerConfig{}));
    VCP_CK(other.noteLoaded(1, 10, 100, false));
    VCP_CK(!other.enqueue(request(1, 10, 100)));
}

void suiteE03PerFrameCap() {
    vcp::StreamingScheduler scheduler;
    VCP_CK(scheduler.configure(vcp::StreamingSchedulerConfig{4, 20000, 75}));
    for (std::uint32_t i = 0; i < 10; ++i) {
        VCP_CK(scheduler.enqueue(request(i, 100 * i, 10)));
    }

    scheduler.beginFrame(0);
    vcp::StreamingRequest out{};
    int dispatched = 0;
    while (scheduler.next(0, out)) {
        ++dispatched;
    }
    VCP_CK(dispatched == 4);
    VCP_CK(scheduler.stats().processed == 4);
    VCP_CK(scheduler.queued() == 6);
    VCP_CK(scheduler.stats().capped_frames == 1);

    // A new frame gets a fresh burst; the four nearest were already taken.
    scheduler.beginFrame(1000);
    VCP_CK(scheduler.next(1000, out));
    VCP_CK(out.distance_cm == 400);
}

void suiteE04TimeBudget() {
    vcp::StreamingScheduler scheduler;
    VCP_CK(scheduler.configure(vcp::StreamingSchedulerConfig{32, 2000, 75}));
    for (std::uint32_t i = 0; i < 10; ++i) {
        VCP_CK(scheduler.enqueue(request(i, 10, 10)));
    }
    scheduler.beginFrame(1000);

    vcp::StreamingRequest out{};
    int dispatched = 0;
    std::uint64_t now = 1000;
    while (scheduler.next(now, out)) {
        ++dispatched;
        now += 600; // each disk request costs 600 us in this model
    }
    VCP_CK(dispatched == 4); // 1800 us of the 2000 us budget
    VCP_CK(scheduler.stats().capped_frames == 1);

    // A backwards timestamp is refused and does not dispatch.
    scheduler.beginFrame(5000);
    VCP_CK(!scheduler.next(4999, out));
}

void suiteE05Priority() {
    vcp::StreamingScheduler scheduler;
    VCP_CK(scheduler.configure(vcp::StreamingSchedulerConfig{4, 20000, 75}));
    VCP_CK(scheduler.enqueue(request(1, 500, 10)));
    VCP_CK(scheduler.enqueue(request(2, 100, 10)));
    VCP_CK(scheduler.enqueue(request(3, 100, 10))); // tie: lower id first

    scheduler.beginFrame(0);
    vcp::StreamingRequest out{};
    VCP_CK(scheduler.next(0, out));
    VCP_CK(out.id == 2);
    VCP_CK(scheduler.next(0, out));
    VCP_CK(out.id == 3);
    VCP_CK(scheduler.next(0, out));
    VCP_CK(out.id == 1);
    VCP_CK(!scheduler.next(0, out));
}

void suiteE06Cancellation() {
    vcp::StreamingScheduler scheduler;
    VCP_CK(scheduler.configure(vcp::StreamingSchedulerConfig{4, 20000, 75}));
    VCP_CK(scheduler.enqueue(request(1, 300, 10)));
    VCP_CK(scheduler.enqueue(request(2, 100, 10)));

    VCP_CK(scheduler.cancel(2));
    VCP_CK(scheduler.queued() == 1);
    VCP_CK(!scheduler.cancel(2)); // already gone
    VCP_CK(!scheduler.cancel(77));

    scheduler.beginFrame(0);
    vcp::StreamingRequest out{};
    VCP_CK(scheduler.next(0, out));
    VCP_CK(out.id == 1);
    VCP_CK(scheduler.stats().cancelled == 1);
}

void suiteE07Eviction() {
    vcp::StreamingScheduler scheduler;
    VCP_CK(scheduler.configure(vcp::StreamingSchedulerConfig{4, 20000, 75}));
    VCP_CK(scheduler.noteLoaded(1, 100, 700, false));  // near
    VCP_CK(scheduler.noteLoaded(2, 9000, 600, false)); // far
    VCP_CK(scheduler.workingSetBytes() == 1300);

    vcp::StreamingRequest victims[4]{};
    // 75% of 1000 = 750 bytes: the far resource must go first.
    VCP_CK(scheduler.evictToBudget(1000, victims, 4) == 1);
    VCP_CK(victims[0].id == 2);
    VCP_CK(scheduler.workingSetBytes() == 700);
    VCP_CK(!scheduler.isResident(2));
    VCP_CK(scheduler.isResident(1));

    // Pinned resources are never evicted; the search falls back to the rest.
    VCP_CK(scheduler.noteLoaded(3, 9900, 400, true));
    VCP_CK(scheduler.workingSetBytes() == 1100);
    VCP_CK(scheduler.evictToBudget(1000, victims, 4) == 1);
    VCP_CK(victims[0].id == 1);
    VCP_CK(scheduler.isResident(3));
    VCP_CK(scheduler.isPinned(3));

    // Only pinned left and still over budget: nothing is forced.
    VCP_CK(scheduler.evictToBudget(1, victims, 4) == 0);
    VCP_CK(scheduler.workingSetBytes() == 400);

    // Degenerate arguments.
    VCP_CK(scheduler.evictToBudget(1, nullptr, 4) == 0);
    VCP_CK(scheduler.evictToBudget(1, victims, 0) == 0);
}

void suiteE08ResidencyAccounting() {
    vcp::StreamingScheduler scheduler;
    VCP_CK(scheduler.configure(vcp::StreamingSchedulerConfig{}));

    VCP_CK(scheduler.noteLoaded(5, 100, 200, false));
    VCP_CK(scheduler.workingSetBytes() == 200);
    // Same id, smaller size: the delta is subtracted, not added again.
    VCP_CK(scheduler.noteLoaded(5, 120, 150, false));
    VCP_CK(scheduler.workingSetBytes() == 150);
    VCP_CK(scheduler.noteUnloaded(5));
    VCP_CK(scheduler.workingSetBytes() == 0);
    VCP_CK(!scheduler.noteUnloaded(5));

    // Resident capacity is bounded and reports overflow.
    for (std::uint32_t id = 0; id < vcp::StreamingScheduler::kResidentCapacity; ++id) {
        VCP_CK(scheduler.noteLoaded(id, id, 1, false));
    }
    VCP_CK(!scheduler.noteLoaded(9000, 1, 1, false));
    VCP_CK(scheduler.stats().resident_full == 1);
}

void suiteE09Progress() {
    vcp::StreamingScheduler scheduler;
    VCP_CK(scheduler.configure(vcp::StreamingSchedulerConfig{4, 20000, 75}));
    for (std::uint32_t i = 0; i < 100; ++i) {
        VCP_CK(scheduler.enqueue(request(i, i * 10, 10)));
    }

    vcp::StreamingRequest out{};
    int frames = 0;
    while (scheduler.queued() > 0 && frames < 100) {
        scheduler.beginFrame(static_cast<std::uint64_t>(frames) * 33333);
        while (scheduler.next(static_cast<std::uint64_t>(frames) * 33333, out)) {
        }
        ++frames;
    }
    VCP_CK(frames == 25); // 100 requests at 4 per frame
    VCP_CK(scheduler.stats().processed == 100);
    VCP_CK(scheduler.queued() == 0);
}

void suiteE10Determinism() {
    vcp::StreamingScheduler a;
    vcp::StreamingScheduler b;
    const vcp::StreamingSchedulerConfig config{3, 5000, 70};
    VCP_CK(a.configure(config));
    VCP_CK(b.configure(config));

    for (std::uint32_t i = 0; i < 40; ++i) {
        const auto r = request((i * 7) % 40, (i * 37) % 900, 1 + i);
        VCP_CK(a.enqueue(r));
        VCP_CK(b.enqueue(r));
    }
    for (int frame = 0; frame < 10; ++frame) {
        const auto now = static_cast<std::uint64_t>(frame) * 33333;
        a.beginFrame(now);
        b.beginFrame(now);
        vcp::StreamingRequest ra{};
        vcp::StreamingRequest rb{};
        while (a.next(now, ra)) {
            VCP_CK(b.next(now, rb));
            VCP_CK(ra.id == rb.id);
            VCP_CK(ra.distance_cm == rb.distance_cm);
            VCP_CK(ra.bytes == rb.bytes);
        }
    }
    VCP_CK(a.stats().processed == b.stats().processed);
    VCP_CK(a.queued() == b.queued());
}

void suiteE11OverflowPreservesAccounting() {
    constexpr auto max = (std::numeric_limits<std::uint64_t>::max)();
    vcp::StreamingScheduler scheduler;
    VCP_CK(scheduler.configure(vcp::StreamingSchedulerConfig{}));
    VCP_CK(scheduler.noteLoaded(1, 10, max - 3, true));
    VCP_CK(scheduler.enqueue(request(2, 20, 4)));
    VCP_CK(!scheduler.noteLoaded(2, 20, 4, false));
    VCP_CK(scheduler.queued() == 1);
    VCP_CK(!scheduler.isResident(2));
    VCP_CK(scheduler.workingSetBytes() == max - 3);
    VCP_CK(scheduler.noteLoaded(2, 20, 3, false));
    VCP_CK(!scheduler.noteLoaded(2, 0, 4, true));
    VCP_CK(!scheduler.isPinned(2));
    VCP_CK(scheduler.workingSetBytes() == max);
    VCP_CK(scheduler.noteUnloaded(1));
    VCP_CK(scheduler.workingSetBytes() == 3);

    vcp::StreamingRequest victim{};
    VCP_CK(scheduler.evictToBudget(0, &victim, 1) == 1);
    VCP_CK(scheduler.noteLoaded(1, 10, max, false));
    VCP_CK(scheduler.evictToBudget(0, &victim, 1) == 1);
    VCP_CK(scheduler.stats().bytes_evicted == max);
    VCP_CK(scheduler.workingSetBytes() == 0);
}

} // namespace

int main() {
    std::cout << "STREAM-001 - bounded streaming scheduler (C++17)\n";
#ifdef NDEBUG
    std::cout << "build: NDEBUG defined (Release-style)\n";
#else
    std::cout << "build: assertions enabled (Debug-style)\n";
#endif
    std::cout << '\n';

    VCP_CK(harnessCountsFalseCondition());

    std::cout << "configuration, queue and caps\n";
    suiteE01Configuration();
    suiteE02QueueAndDuplicates();
    suiteE03PerFrameCap();
    suiteE04TimeBudget();

    std::cout << "priority, cancellation and memory pressure\n";
    suiteE05Priority();
    suiteE06Cancellation();
    suiteE07Eviction();
    suiteE08ResidencyAccounting();
    suiteE11OverflowPreservesAccounting();

    std::cout << "progress and determinism\n";
    suiteE09Progress();
    suiteE10Determinism();

    std::cout << '\n';
    if (g_failures != 0) {
        std::cerr << "STREAM-001: FAILED - " << g_failures << " of " << g_checks
                  << " checks failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "STREAM-001: ok - " << g_checks << " checks, 0 failed\n";
    return EXIT_SUCCESS;
}

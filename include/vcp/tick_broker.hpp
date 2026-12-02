#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace vcp {
// Portable prototype; every call on the same host/game thread.
// Caller supplies a unique nonzero provider lifetime ID. Never reuse it
// across a restart of the provider in the same process.
struct Tick { std::uint64_t epoch; std::uint64_t sequence; };
struct Subscription { std::uint64_t provider=0, serial=0; };
constexpr bool sameSubscription(Subscription a,Subscription b) noexcept {
    return a.provider==b.provider && a.serial==b.serial;
}
using TickCallback = void(*)(void*,Tick) noexcept;
enum class TickResult { Ok, Invalid, Duplicate, Full, Busy, Stale, Missing, Closed, Exhausted };
enum class TickOrder { Registration, Owner };
class TickBroker {
public:
    static constexpr std::size_t capacity=16;
    explicit TickBroker(std::uint64_t provider,
                        TickOrder order = TickOrder::Registration) noexcept
        : provider_(provider), order_(order) {}
    TickBroker(const TickBroker&)=delete;
    TickBroker& operator=(const TickBroker&)=delete;
    TickResult subscribe(std::uint32_t owner,TickCallback fn,void* context,Subscription& out) noexcept;
    TickResult unsubscribe(Subscription token) noexcept;
    TickResult dispatch(Tick tick) noexcept;
    // Never silently discard a live callback. Host must detach all clients.
    TickResult close() noexcept;
private:
    struct Entry { std::uint32_t owner=0; TickCallback fn=nullptr; void* context=nullptr; Subscription token{}; };
    const std::uint64_t provider_;
    const TickOrder order_;
    std::uint64_t next_=1;
    std::array<Entry,capacity> entries_{};
    std::size_t count_=0;
    Tick last_{0,0};
    bool dispatching_=false,closed_=false;
};
}

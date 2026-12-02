#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace vcp {
// Portable prototype only. All calls must be on the same game thread.
// No GTA address, DLL loading, exported ABI or native hook in this class.
struct Tick { std::uint64_t epoch; std::uint64_t sequence; };
using TickCallback = void(*)(void*,Tick) noexcept;
enum class TickResult { Ok, Invalid, Duplicate, Full, Busy, Stale, Missing };
class TickBroker {
public:
    static constexpr std::size_t capacity=16;
    TickBroker()=default;
    TickBroker(const TickBroker&)=delete;
    TickBroker& operator=(const TickBroker&)=delete;
    TickResult subscribe(std::uint32_t owner,TickCallback fn,void* context) noexcept;
    TickResult unsubscribe(std::uint32_t owner) noexcept;
    TickResult dispatch(Tick tick) noexcept;
private:
    struct Entry { std::uint32_t owner=0; TickCallback fn=nullptr; void* context=nullptr; };
    std::array<Entry,capacity> entries_{};
    std::size_t count_=0;
    Tick last_{0,0};
    bool dispatching_=false;
};
}

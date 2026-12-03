#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>

#ifdef _WIN32
#include <Windows.h>
#include <psapi.h>
#endif

namespace endurance {

constexpr std::uint64_t mib = 1024 * 1024;
constexpr std::size_t sampleCount = 9;

struct Resources {
    std::uint64_t handles{};
    std::uint64_t privateBytes{};
    std::uint64_t workingSetBytes{};
    std::uint64_t peakCommitBytes{};
};

#ifdef _WIN32
inline bool measure(Resources& result) noexcept {
    PROCESS_MEMORY_COUNTERS_EX memory{};
    memory.cb = sizeof(memory);
    DWORD handles{};
    const auto process = GetCurrentProcess();
    if (!GetProcessHandleCount(process, &handles) ||
        !K32GetProcessMemoryInfo(process, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory), memory.cb)) {
        return false;
    }
    result = {handles, memory.PrivateUsage, memory.WorkingSetSize, memory.PeakPagefileUsage};
    return true;
}
#endif

using Series = std::array<Resources, sampleCount>;

inline bool retainedHandles(const Series& series) noexcept {
    for (const auto& sample : series) {
        if (sample.handles > series.front().handles) return true;
    }
    return false;
}

// A sustained upward flag, not a leak diagnosis. Ignore isolated spikes and
// plateaus. Require a large late offset and growth within the late windows.
inline bool privateGrowth(const Series& series) noexcept {
    const auto base = series.front().privateBytes;
    const auto firstLate = series[series.size() - 3].privateBytes;
    for (std::size_t i = series.size() - 3; i < series.size(); ++i) {
        if (series[i].privateBytes < base || series[i].privateBytes - base < 4 * mib) return false;
        if (series[i].privateBytes < series[i - 1].privateBytes) return false;
    }
    return series.back().privateBytes - firstLate >= 2 * mib;
}

inline void print(const char* label, const Series& series) {
    std::cout << label << " window,handles,private_bytes,working_set_bytes,peak_commit_bytes\n";
    for (std::size_t i = 0; i < series.size(); ++i) {
        const auto& sample = series[i];
        std::cout << i << ',' << sample.handles << ',' << sample.privateBytes << ','
                  << sample.workingSetBytes << ',' << sample.peakCommitBytes << '\n';
    }
    std::cout << label << " handles_above_baseline=" << retainedHandles(series)
              << " persistent_private_growth=" << privateGrowth(series) << '\n';
}

} // namespace endurance

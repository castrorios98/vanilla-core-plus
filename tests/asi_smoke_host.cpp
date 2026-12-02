#include "vcp/bootstrap_status.hpp"

#include <Windows.h>
#include <psapi.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <thread>

namespace {

using InitializeAsi = void(__cdecl*)();
using GetBootstrapStatus = std::uint32_t(__cdecl*)();
using GetBootstrapLog = std::uint32_t(__cdecl*)(char*, std::uint32_t);

template <typename Function>
Function loadExport(HMODULE module, const char* name) noexcept {
    const auto address = GetProcAddress(module, name);
    Function function{};
    static_assert(sizeof(function) == sizeof(address),
                  "Windows function pointers must have matching sizes.");
    std::memcpy(&function, &address, sizeof(function));
    return function;
}

struct Resources {
    DWORD handles = 0;
    SIZE_T privateBytes = 0;
    SIZE_T workingSetBytes = 0;
    SIZE_T peakCommitBytes = 0;
};

bool measureResources(Resources& resources) noexcept {
    PROCESS_MEMORY_COUNTERS_EX memory{};
    memory.cb = sizeof(memory);
    const auto process = GetCurrentProcess();
    if (!GetProcessHandleCount(process, &resources.handles) ||
        !K32GetProcessMemoryInfo(process,
                                 reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),
                                 memory.cb)) {
        return false;
    }
    resources.privateBytes = memory.PrivateUsage;
    resources.workingSetBytes = memory.WorkingSetSize;
    resources.peakCommitBytes = memory.PeakPagefileUsage;
    return true;
}

} // namespace

int cycle(const wchar_t* path, vcp::BootstrapStatus expected) {
    const auto module = LoadLibraryW(path);
    if (module == nullptr) {
        std::cerr << "LoadLibraryW failed: " << GetLastError() << '\n';
        return 2;
    }
    MEMORY_BASIC_INFORMATION mapping{};
    if (VirtualQuery(module, &mapping, sizeof(mapping)) == 0 ||
        mapping.AllocationBase != module || mapping.Type != MEM_IMAGE) {
        std::cerr << "Loaded ASI was not mapped as an image.\n";
        FreeLibrary(module);
        return 12;
    }

    const auto initialize = loadExport<InitializeAsi>(module, "InitializeASI");
    const auto get_status =
        loadExport<GetBootstrapStatus>(module, "VcpGetBootstrapStatus");
    const auto get_log = loadExport<GetBootstrapLog>(module, "VcpGetBootstrapLog");
    if (initialize == nullptr || get_status == nullptr || get_log == nullptr) {
        std::cerr << "Required ASI exports were not found.\n";
        FreeLibrary(module);
        return 3;
    }

    const auto not_run = static_cast<std::uint32_t>(vcp::BootstrapStatus::NotRun);
    const auto terminal = static_cast<std::uint32_t>(expected);
    char log_message[160]{};
    if (get_status() != not_run || get_log(log_message, sizeof(log_message)) != 0) {
        std::cerr << "ASI initialization ran during LoadLibrary.\n";
        FreeLibrary(module);
        return 4;
    }

    std::thread callers[8];
    for (int index = 0; index < 8; ++index) {
        callers[index] = std::thread(initialize);
    }
    for (auto& caller : callers) {
        caller.join();
    }

    if (get_status() != terminal) {
        std::cerr << "Host inspection did not produce the expected terminal status.\n";
        FreeLibrary(module);
        return 5;
    }
    const auto message_length = get_log(log_message, sizeof(log_message));
    if (message_length == 0 ||
        std::strlen(log_message) != static_cast<std::size_t>(message_length)) {
        std::cerr << "Bounded bootstrap log was not available.\n";
        FreeLibrary(module);
        return 6;
    }

    char shortLog[4]={'X','X','X','X'};
    if(get_log(nullptr,0)!=0 || get_log(shortLog,0)!=0 || shortLog[0]!='X' ||
       get_log(shortLog,4)!=3 || shortLog[3]!='\0'){
        FreeLibrary(module);return 7;
    }
    initialize();
    char repeatedLog[160]{};
    if (get_status() != terminal ||
        get_log(repeatedLog, sizeof(repeatedLog)) != message_length ||
        std::strcmp(log_message, repeatedLog) != 0) {
        FreeLibrary(module);return 8;
    }
    if (!FreeLibrary(module)) {
        return 9;
    }
    if (VirtualQuery(module, &mapping, sizeof(mapping)) == 0 ||
        (mapping.AllocationBase == module && mapping.Type == MEM_IMAGE)) {
        std::cerr << "ASI image was not released after FreeLibrary.\n";
        return 13;
    }
    return 0;
}

int runCycles(const wchar_t* normalModule, const wchar_t* failureModule, int count) {
    using vcp::BootstrapStatus;
    for (int i = 0; i < count; ++i) {
        if (const int result = cycle(normalModule, BootstrapStatus::UnrecognizedBuild)) {
            return result;
        }
        if (const int result = cycle(failureModule, BootstrapStatus::InspectionFailed)) {
            return result;
        }
    }
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return 1;

    constexpr int cyclesPerWindow = 20;
    std::array<Resources, 4> observations{};
    if (const int warmup = runCycles(argv[1], argv[2], cyclesPerWindow)) {
        return warmup;
    }
    for (std::size_t i = 0; i < observations.size(); ++i) {
        if (i != 0) {
            if (const int result = runCycles(argv[1], argv[2], cyclesPerWindow)) {
                return result;
            }
        }
        if (!measureResources(observations[i])) {
            std::cerr << "Could not measure process resources: " << GetLastError() << '\n';
            return 10;
        }
    }

    // Both fixtures are unloaded and all worker threads joined at each sample.
    // Compare handle counts with the warmed process's own baseline.
    std::cout << "Post-warmup samples, " << cyclesPerWindow
              << " load/init/unload cycles per module between samples\n";
    for (std::size_t i = 0; i < observations.size(); ++i) {
        const auto& sample = observations[i];
        std::cout << "  window=" << i << " handles=" << sample.handles
                  << " private=" << sample.privateBytes
                  << " working_set=" << sample.workingSetBytes
                  << " peak_commit=" << sample.peakCommitBytes << " bytes\n";
    }
    for (const auto& sample : observations) {
        if (sample.handles > observations.front().handles) {
            std::cerr << "Handle count grew after the warmed, unloaded baseline.\n";
            return 11;
        }
    }
    return 0;
}

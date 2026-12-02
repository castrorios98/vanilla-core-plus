// Standalone Win32 test process. It is never linked into VanillaCorePlus.
#include "vcp/bootstrap_status.hpp"

#include <Windows.h>
#include <psapi.h>

#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iostream>

namespace {

bool isSameModulePath(HMODULE module, const wchar_t* expected) {
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(module, path, MAX_PATH);
    return length != 0 && length < MAX_PATH &&
           CompareStringOrdinal(path, -1, expected, -1, TRUE) == CSTR_EQUAL;
}

template <typename Function>
Function exported(HMODULE module, const char* name) {
    const FARPROC address = GetProcAddress(module, name);
    Function function{};
    static_assert(sizeof(function) == sizeof(address));
    std::memcpy(&function, &address, sizeof(function));
    return function;
}

bool reportResources(const char* label) {
    const HANDLE process = GetCurrentProcess();
    DWORD handles = 0;
    PROCESS_MEMORY_COUNTERS_EX memory{};
    memory.cb = sizeof(memory);
    if (!GetProcessHandleCount(process, &handles) ||
        !K32GetProcessMemoryInfo(process,
                                 reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memory),
                                 memory.cb)) {
        return false;
    }
    std::cout << label << ": handles=" << handles
              << ", private=" << memory.PrivateUsage
              << ", working_set=" << memory.WorkingSetSize
              << ", peak_commit=" << memory.PeakPagefileUsage << '\n';
    return true;
}

int fail(const char* message) {
    std::cerr << message << '\n';
    return 1;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    static_assert(sizeof(void*) == 4, "Requires a Win32 host");
    if (argc != 4 || (std::wcscmp(argv[3], L"enabled") != 0 &&
                      std::wcscmp(argv[3], L"disabled") != 0)) {
        return fail("Expected absolute loader and ASI paths plus enabled/disabled");
    }
    const bool enabled = std::wcscmp(argv[3], L"enabled") == 0;
    if (!reportResources("baseline")) return fail("Cannot sample baseline");

    const HMODULE loader = LoadLibraryExW(argv[1], nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!loader || !isSameModulePath(loader, argv[1]) ||
        !GetProcAddress(loader, "IsUltimateASILoader")) {
        return fail("Could not identify the selected Ultimate ASI Loader");
    }

    constexpr wchar_t asiName[] = L"VanillaCorePlus.asi";
    if (GetModuleHandleW(asiName)) return fail("ASI mapped before the configured trigger");
    if (!reportResources("loader armed")) return fail("Cannot sample armed loader");

    // UAL v10.1.0 recognizes this executable's imported Sleep. The host never
    // calls InitializeASI; the loader must discover the plugin and invoke it.
    Sleep(0);
    const HMODULE plugin = GetModuleHandleW(asiName);
    if (!reportResources("after trigger")) return fail("Cannot sample trigger");
    if (!enabled) return plugin ? fail("ASI mapped with LoadPlugins disabled") : 0;
    if (!plugin || !isSameModulePath(plugin, argv[2])) {
        return fail("Loader did not map the selected ASI");
    }

    using Status = std::uint32_t(__cdecl*)();
    using Log = std::uint32_t(__cdecl*)(char*, std::uint32_t);
    const auto status = exported<Status>(plugin, "VcpGetBootstrapStatus");
    const auto log = exported<Log>(plugin, "VcpGetBootstrapLog");
    if (!status || !log || !GetProcAddress(plugin, "InitializeASI")) {
        return fail("Expected Core export missing");
    }
    constexpr auto unknown = static_cast<std::uint32_t>(
        vcp::BootstrapStatus::UnrecognizedBuild);
    char first[160]{};
    const auto length = log(first, static_cast<std::uint32_t>(sizeof(first)));
    if (status() != unknown || length == 0 || length >= sizeof(first) ||
        first[length] != '\0' ||
        !std::strstr(first, "no approved build fingerprints configured")) {
        return fail("Expected an inert unknown executable with a bounded diagnostic");
    }

    Sleep(0);
    char second[160]{};
    if (status() != unknown ||
        log(second, static_cast<std::uint32_t>(sizeof(second))) != length ||
        std::memcmp(first, second, length + 1) != 0) {
        return fail("Status or diagnostic changed after a second trigger");
    }
    if (!reportResources("after repeat")) return fail("Cannot sample repeat");
    std::cout << "UnrecognizedBuild: " << first << '\n';
    // UAL pins itself after startup. This test exits the process normally.
    return 0;
}

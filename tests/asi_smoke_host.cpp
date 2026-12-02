#include "vcp/bootstrap_status.hpp"

#include <Windows.h>

#include <cstdint>
#include <cstring>
#include <iostream>
#include <thread>

namespace {

using InitializeAsi = void(__cdecl*)();
using GetBootstrapStatus = std::uint32_t(__cdecl*)();

template <typename Function>
Function loadExport(HMODULE module, const char* name) noexcept {
    const auto address = GetProcAddress(module, name);
    Function function{};
    static_assert(sizeof(function) == sizeof(address),
                  "Windows function pointers must have matching sizes.");
    std::memcpy(&function, &address, sizeof(function));
    return function;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) {
        std::cerr << "Expected the ASI module path.\n";
        return 1;
    }

    const auto module = LoadLibraryW(argv[1]);
    if (module == nullptr) {
        std::cerr << "LoadLibraryW failed: " << GetLastError() << '\n';
        return 2;
    }

    const auto initialize = loadExport<InitializeAsi>(module, "InitializeASI");
    const auto get_status =
        loadExport<GetBootstrapStatus>(module, "VcpGetBootstrapStatus");
    if (initialize == nullptr || get_status == nullptr) {
        std::cerr << "Required ASI exports were not found.\n";
        FreeLibrary(module);
        return 3;
    }

    const auto not_run = static_cast<std::uint32_t>(vcp::BootstrapStatus::NotRun);
    const auto unrecognized =
        static_cast<std::uint32_t>(vcp::BootstrapStatus::UnrecognizedBuild);
    if (get_status() != not_run) {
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

    if (get_status() != unrecognized) {
        std::cerr << "Host PE inspection did not produce the expected "
                     "read-only unknown-build status.\n";
        FreeLibrary(module);
        return 5;
    }

    FreeLibrary(module);
    return 0;
}

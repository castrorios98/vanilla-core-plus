#include "vcp/bootstrap_status.hpp"

#include <Windows.h>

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

} // namespace

int cycle(const wchar_t* path, vcp::BootstrapStatus expected) {
    const auto module = LoadLibraryW(path);
    if (module == nullptr) {
        std::cerr << "LoadLibraryW failed: " << GetLastError() << '\n';
        return 2;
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
    if(!FreeLibrary(module))return 9;
    return 0;
}

int wmain(int argc,wchar_t** argv){
    if(argc!=3)return 1;
    using vcp::BootstrapStatus;
    if (const int failure = cycle(argv[2], BootstrapStatus::InspectionFailed)) {
        return failure;
    }
    std::cout << "Injected read failure remained terminal after repeated initialization\n";
    DWORD before=0,after=0;
    if(const int warm=cycle(argv[1], BootstrapStatus::UnrecognizedBuild))return warm;
    if(!GetProcessHandleCount(GetCurrentProcess(),&before))return 10;
    for(int i=0;i<20;++i){
        if(const int result=cycle(argv[1], BootstrapStatus::UnrecognizedBuild))return result;
    }
    if(!GetProcessHandleCount(GetCurrentProcess(),&after))return 11;
    std::cout<<"20 load/init/unload cycles after warmup; handles before="<<before<<", after="<<after<<'\n';
    return 0;
}

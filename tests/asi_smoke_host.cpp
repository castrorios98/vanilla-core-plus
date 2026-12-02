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

int cycle(const wchar_t* path) {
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
    const auto unrecognized =
        static_cast<std::uint32_t>(vcp::BootstrapStatus::UnrecognizedBuild);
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

    if (get_status() != unrecognized) {
        std::cerr << "Host PE inspection did not produce the expected "
                     "read-only unknown-build status.\n";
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
    if(get_status()!=unrecognized || get_log(log_message,sizeof(log_message))!=message_length){
        FreeLibrary(module);return 8;
    }
    if(!FreeLibrary(module))return 9;
    return 0;
}

int wmain(int argc,wchar_t** argv){
    if(argc!=2)return 1;
    DWORD before=0,after=0;
    if(const int warm=cycle(argv[1]))return warm;
    if(!GetProcessHandleCount(GetCurrentProcess(),&before))return 10;
    for(int i=0;i<20;++i){
        if(const int result=cycle(argv[1]))return result;
    }
    if(!GetProcessHandleCount(GetCurrentProcess(),&after))return 11;
    std::cout<<"20 load/init/unload cycles after warmup; handles before="<<before<<", after="<<after<<'\n';
    return 0;
}

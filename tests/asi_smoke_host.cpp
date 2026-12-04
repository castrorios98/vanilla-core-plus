#include "vcp/bootstrap_status.hpp"
#include "process_resources.hpp"

#include <Windows.h>
#include <cwchar>

#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <thread>

namespace {

using InitializeAsi = void(__cdecl*)();
using GetBootstrapStatus = std::uint32_t(__cdecl*)();
using GetBootstrapLog = std::uint32_t(__cdecl*)(char*, std::uint32_t);
using GetHostFingerprint = std::uint32_t(__cdecl*)(std::uint8_t*, std::uint32_t);
using GetHostPeTimestamp = std::uint32_t(__cdecl*)();
using GetHostImageSize = std::uint32_t(__cdecl*)();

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
    const auto fingerprint = loadExport<GetHostFingerprint>(module, "VcpGetHostFingerprint");
    const auto get_pe_timestamp = loadExport<GetHostPeTimestamp>(module, "VcpGetHostPeTimestamp");
    const auto get_image_size = loadExport<GetHostImageSize>(module, "VcpGetHostImageSize");
    if (initialize == nullptr || get_status == nullptr || get_log == nullptr ||
        fingerprint == nullptr || get_pe_timestamp == nullptr || get_image_size == nullptr) {
        std::cerr << "Required ASI exports were not found.\n";
        FreeLibrary(module);
        return 3;
    }

    std::array<std::uint8_t, 32> beforeInit{};
    beforeInit.fill(0xA5);
    if (fingerprint(beforeInit.data(), static_cast<std::uint32_t>(beforeInit.size())) != 0 ||
        beforeInit.front() != 0xA5 || beforeInit.back() != 0xA5) {
        std::cerr << "Fingerprint must be unavailable before bootstrap.\\n";
        FreeLibrary(module);
        return 17;
    }
    // PE identity fields must also be unavailable (fail-closed) before bootstrap.
    if (get_pe_timestamp() != 0 || get_image_size() != 0) {
        std::cerr << "PE identity fields must return 0 before bootstrap.\n";
        FreeLibrary(module);
        return 32;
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
    // After a successful bootstrap, PE identity fields must be non-zero.
    // After a failed bootstrap (InspectionFailed), they must stay zero.
    const bool expectPeFields = (expected == vcp::BootstrapStatus::UnrecognizedBuild);
    const auto observed_timestamp = get_pe_timestamp();
    const auto observed_image_size = get_image_size();
    if (expectPeFields && (observed_timestamp == 0 || observed_image_size == 0)) {
        std::cerr << "PE identity fields must be non-zero after successful bootstrap.\n";
        FreeLibrary(module);
        return 33;
    }
    if (!expectPeFields && (observed_timestamp != 0 || observed_image_size != 0)) {
        std::cerr << "PE identity fields must remain zero after failed bootstrap.\n";
        FreeLibrary(module);
        return 34;
    }
    std::array<std::uint8_t, 34> digest{};
    digest.fill(0xA5);
    if (fingerprint(nullptr, 32) != 0 || fingerprint(digest.data(), 31) != 0 ||
        digest.front() != 0xA5 || digest.back() != 0xA5) {
        std::cerr << "Fingerprint export violated its buffer contract.\\n";
        FreeLibrary(module);
        return 14;
    }
    const auto expectedDigestLength = expected == vcp::BootstrapStatus::UnrecognizedBuild ? 32u : 0u;
    if (fingerprint(digest.data() + 1, 32) != expectedDigestLength ||
        digest.front() != 0xA5 || digest.back() != 0xA5) {
        std::cerr << "Fingerprint export failed its read-only diagnostic contract.\\n";
        FreeLibrary(module);
        return 15;
    }


    if (expectedDigestLength == 32u) {
        std::array<std::uint8_t, 32> second{};
        if (fingerprint(second.data(), 32) != 32 ||
            std::memcmp(second.data(), digest.data() + 1, 32) != 0) {
            std::cerr << "Cached fingerprint was not stable.\\n";
            FreeLibrary(module);
            return 18;
        }
    }

    if (get_status() != terminal) {
        std::cerr << "Fingerprint diagnostic changed bootstrap state.\\n";
        FreeLibrary(module);
        return 16;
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


namespace {

struct RetainedResource {
    HANDLE event{};
    void* committed{};

    bool allocate() noexcept {
        event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        committed = VirtualAlloc(nullptr, static_cast<SIZE_T>(endurance::mib),
                                 MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
        return event != nullptr && committed != nullptr;
    }

    bool release() noexcept {
        const bool eventReleased = !event || CloseHandle(event);
        const bool memoryReleased = !committed || VirtualFree(committed, 0, MEM_RELEASE);
        if (eventReleased) event = nullptr;
        if (memoryReleased) committed = nullptr;
        return eventReleased && memoryReleased;
    }

    ~RetainedResource() { release(); }
};

int runResourceControls() {
    using namespace endurance;
    // Exercise both APIs before recording the baseline.
    RetainedResource warmup;
    if (!warmup.allocate() || !warmup.release()) return 20;

    Series balanced{}, retained{};
    if (!measure(balanced.front())) return 21;
    for (std::size_t i = 1; i < balanced.size(); ++i) {
        RetainedResource control;
        if (!control.allocate() || !control.release() || !measure(balanced[i])) return 22;
    }
    print("balanced_control", balanced);
    if (retainedHandles(balanced) || privateGrowth(balanced)) return 23;

    std::array<RetainedResource, sampleCount - 1> controls{};
    if (!measure(retained.front())) return 24;
    for (std::size_t i = 0; i < controls.size(); ++i) {
        if (!controls[i].allocate() || !measure(retained[i + 1])) return 25;
    }
    print("retained_control", retained);
    for (auto& control : controls) if (!control.release()) return 26;
    Resources after{};
    if (!measure(after)) return 27;
    std::cout << "control_after_release handles=" << after.handles
              << " private_bytes=" << after.privateBytes << '\n';
    const auto& baseline = retained.front();
    const auto& peak = retained.back();
    const bool measuredHandleDelta = peak.handles == baseline.handles + controls.size();
    const bool releaseRecovered = after.handles == baseline.handles &&
        after.privateBytes <= baseline.privateBytes + mib;
    if (!retainedHandles(retained) || !privateGrowth(retained) ||
        !measuredHandleDelta || !releaseRecovered) return 28;
    return 0;
}

int runEndurance(const wchar_t* normal, const wchar_t* failure) {
    constexpr int pairsPerWindow = 60;
    endurance::Series samples{};
    // Reuse the existing concurrent initializer and unload oracles.
    if (const int result = runCycles(normal, failure, pairsPerWindow)) return result;
    if (!endurance::measure(samples.front())) return 29;
    for (std::size_t i = 1; i < samples.size(); ++i) {
        if (const int result = runCycles(normal, failure, pairsPerWindow)) return result;
        if (!endurance::measure(samples[i])) return 30;
    }
    std::cout << pairsPerWindow << " pairs per interval; two module cycles per pair\n";
    endurance::print("asi_host", samples);
    if (endurance::retainedHandles(samples) || endurance::privateGrowth(samples)) return 31;
    return 0;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc == 2 && std::wcscmp(argv[1], L"--resource-controls") == 0) return runResourceControls();
    if (argc == 4 && std::wcscmp(argv[1], L"--resilience") == 0) return runEndurance(argv[2], argv[3]);
    if (argc != 3) return 1;

    constexpr int cyclesPerWindow = 20;
    std::array<endurance::Resources, 4> observations{};
    if (const int warmup = runCycles(argv[1], argv[2], cyclesPerWindow)) {
        return warmup;
    }
    for (std::size_t i = 0; i < observations.size(); ++i) {
        if (i != 0) {
            if (const int result = runCycles(argv[1], argv[2], cyclesPerWindow)) {
                return result;
            }
        }
        if (!endurance::measure(observations[i])) {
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

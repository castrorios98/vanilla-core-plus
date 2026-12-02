#include "vcp/bootstrap_status.hpp"
#include "vcp/host_executable.hpp"

#include <Windows.h>

#include <atomic>
#include <cstdint>

namespace {

std::atomic<vcp::BootstrapStatus> g_bootstrap_status{
    vcp::BootstrapStatus::NotRun};

} // namespace

extern "C" __declspec(dllexport) void __cdecl InitializeASI() noexcept {
    auto expected = vcp::BootstrapStatus::NotRun;
    if (!g_bootstrap_status.compare_exchange_strong(
            expected, vcp::BootstrapStatus::InProgress,
            std::memory_order_acq_rel, std::memory_order_acquire)) {
        return;
    }

    const auto inspection = vcp::inspectHostExecutable();
    g_bootstrap_status.store(
        inspection ? vcp::BootstrapStatus::UnrecognizedBuild
                   : vcp::BootstrapStatus::InspectionFailed,
        std::memory_order_release);
}

extern "C" __declspec(dllexport) std::uint32_t __cdecl
VcpGetBootstrapStatus() noexcept {
    return static_cast<std::uint32_t>(
        g_bootstrap_status.load(std::memory_order_acquire));
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
    }
    return TRUE;
}

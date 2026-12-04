#include "vcp/bootstrap_status.hpp"
#include "vcp/host_executable.hpp"
#include "vcp/log_buffer.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace {

std::atomic<vcp::BootstrapStatus> g_bootstrap_status{
    vcp::BootstrapStatus::NotRun};
vcp::BoundedLog g_bootstrap_log;
std::array<std::uint8_t, 32> g_host_digest{};
std::uint32_t g_host_pe_timestamp{0};
std::uint32_t g_host_image_size{0};

} // namespace

extern "C" __declspec(dllexport) void __cdecl InitializeASI() noexcept {
    auto expected = vcp::BootstrapStatus::NotRun;
    if (!g_bootstrap_status.compare_exchange_strong(
            expected, vcp::BootstrapStatus::InProgress,
            std::memory_order_acq_rel, std::memory_order_acquire)) {
        return;
    }

    const auto inspection = vcp::inspectHostExecutable();
    // Publish the fingerprint once, before the terminal status release-store.
    // Consumers acquire the status before reading the immutable bytes.
    if (inspection && inspection.pe) {
        g_host_digest       = inspection.pe.fingerprint.sha256;
        g_host_pe_timestamp = inspection.pe.fingerprint.pe_timestamp;
        g_host_image_size   = inspection.pe.fingerprint.image_size;
    }
    g_bootstrap_log.push(
        inspection ? vcp::LogLevel::Info : vcp::LogLevel::Warning,
        inspection
            ? "Host executable identified; no approved build fingerprints configured."
            : "Host executable inspection failed; features remain disabled.");
    g_bootstrap_status.store(
        inspection ? vcp::BootstrapStatus::UnrecognizedBuild
                   : vcp::BootstrapStatus::InspectionFailed,
        std::memory_order_release);
}

// Read-only diagnostic. Does not admit a game build, publish police evidence,
// or install a native hook. Call only outside loader lock.
extern "C" __declspec(dllexport) std::uint32_t __cdecl
VcpGetHostFingerprint(std::uint8_t* output, std::uint32_t capacity) noexcept {
    constexpr std::uint32_t bytes = 32;
    if (output == nullptr || capacity < bytes ||
        g_bootstrap_status.load(std::memory_order_acquire) !=
            vcp::BootstrapStatus::UnrecognizedBuild) return 0;
    std::memcpy(output, g_host_digest.data(), bytes);
    return bytes;
}

extern "C" __declspec(dllexport) std::uint32_t __cdecl
VcpGetBootstrapStatus() noexcept {
    return static_cast<std::uint32_t>(
        g_bootstrap_status.load(std::memory_order_acquire));
}

extern "C" __declspec(dllexport) std::uint32_t __cdecl
VcpGetBootstrapLog(char* output, std::uint32_t capacity) noexcept {
    if (output == nullptr || capacity == 0) {
        return 0;
    }

    const auto snapshot = g_bootstrap_log.snapshot();
    if (snapshot.count == 0) {
        output[0] = '\0';
        return 0;
    }

    const auto& message = snapshot.entries[snapshot.count - 1].message;
    std::size_t length = 0;
    while (length < message.size() && message[length] != '\0') {
        ++length;
    }
    const auto copied = (std::min)(length, static_cast<std::size_t>(capacity - 1));
    if (copied != 0) {
        std::memcpy(output, message.data(), copied);
    }
    output[copied] = '\0';
    return static_cast<std::uint32_t>(copied);
}

// Read-only PE identity fields cached at bootstrap. Fail-closed: return 0
// until bootstrap completes with UnrecognizedBuild. These values are written
// once before the terminal status store and are safe to read after acquiring
// the status with memory_order_acquire.
extern "C" __declspec(dllexport) std::uint32_t __cdecl
VcpGetHostPeTimestamp() noexcept {
    if (g_bootstrap_status.load(std::memory_order_acquire) !=
            vcp::BootstrapStatus::UnrecognizedBuild) return 0;
    return g_host_pe_timestamp;
}

extern "C" __declspec(dllexport) std::uint32_t __cdecl
VcpGetHostImageSize() noexcept {
    if (g_bootstrap_status.load(std::memory_order_acquire) !=
            vcp::BootstrapStatus::UnrecognizedBuild) return 0;
    return g_host_image_size;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
    }
    return TRUE;
}

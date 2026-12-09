#include "vcp/bootstrap_status.hpp"
#include "vcp/config.hpp"
#include "vcp/diagnostics_session.hpp"
#include "vcp/game_diagnostics.hpp"
#include "vcp/gta_diagnostics_adapter.hpp"
#include "vcp/executable_identity.hpp"
#include "vcp/gta_diagnostics_native.hpp"
#include "vcp/host_executable.hpp"
#include "vcp/log_buffer.hpp"

#include <Windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <string>
#include <thread>

namespace {

std::atomic<vcp::BootstrapStatus> g_bootstrap_status{
    vcp::BootstrapStatus::NotRun};
vcp::BoundedLog g_bootstrap_log;
std::array<std::uint8_t, 32> g_host_digest{};
std::uint32_t g_host_pe_timestamp{0};
std::uint32_t g_host_image_size{0};

// CORE-050 — accredited passive diagnostics runtime state. Everything below is
// prepared once during InitializeASI, runs on the sampler thread only, and is
// torn down on DLL_PROCESS_DETACH. No frame hook, no game writes.
enum class DiagnosticsState : std::uint32_t {
    Disabled = 0,
    // Requested but the host build was not accredited: nothing runs.
    Blocked = 1,
    // Accredited, but [GameDiagnostics] Enabled=0: prepared, not sampling.
    AccreditedIdle = 2,
    Sampling = 3,
};

std::atomic<DiagnosticsState> g_diag_state{DiagnosticsState::Disabled};
std::atomic<std::uint32_t> g_diag_profile_id{0};

vcp::FileLogSink g_sample_sink;
vcp::GtaDiagnosticsAdapter g_adapter;
vcp::SelfImageReader g_reader;
vcp::GtaNativeSourceProfile g_profile{};
vcp::StreamingPressureTracker g_tracker{};
std::atomic<bool> g_stop{false};
std::atomic<bool> g_flush_request{false};
std::thread g_sampler;

constexpr std::uint32_t kSamplePeriodMs = 500;
constexpr std::uint32_t kSampleLogEvery = 5;   // one logged line per 2.5 s
constexpr std::uint64_t kFlushIntervalUs = 30000000; // 30 s

bool readIniFile(const char* path, std::string& text) noexcept {
    std::FILE* file = nullptr;
    if (fopen_s(&file, path, "rb") != 0 || file == nullptr) {
        return false;
    }
    char buffer[4096];
    std::size_t total = 0;
    bool ok = true;
    while (true) {
        const std::size_t got = fread(buffer, 1, sizeof(buffer), file);
        if (got == 0) {
            break;
        }
        total += got;
        if (total > 16 * 1024) {
            ok = false;
            break;
        }
        text.append(buffer, got);
    }
    fclose(file);
    return ok;
}

void buildIniPath(HINSTANCE instance, char (&path)[vcp::FileLogSink::kPathCapacity]) noexcept {
    DWORD length = GetModuleFileNameA(instance, path, static_cast<DWORD>(sizeof(path)));
    if (length == 0 || length >= sizeof(path)) {
        path[0] = '\0';
        return;
    }
    while (length > 0 && path[length - 1] != '\\') {
        --length;
    }
    std::snprintf(path + length, sizeof(path) - length, "VanillaCorePlus.ini");
}

std::uint32_t digestMatches(const std::array<std::uint8_t, 32>& observed,
                            const std::array<std::uint8_t, 32>& expected) noexcept {
    return std::memcmp(observed.data(), expected.data(), 32) == 0 ? 1u : 0u;
}

void appendLogLine(const char* line) noexcept {
    if (line == nullptr) return;
    g_sample_sink.append(line, std::strlen(line));
}

void samplerLoop(std::uint32_t profile_id) noexcept {
    std::uint32_t tick = 0;
    std::uint64_t last_flush_us = vcp::monotonicNowUs();
    char line[176];

    while (!g_stop.load(std::memory_order_acquire)) {
        std::this_thread::sleep_for(
            std::chrono::milliseconds(kSamplePeriodMs));
        if (g_stop.load(std::memory_order_acquire)) {
            break;
        }

        const std::uintptr_t base =
            reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
        const auto sample =
            vcp::sampleStreaming(g_reader, base, g_profile);
        const std::uint64_t now_us = vcp::monotonicNowUs();
        const bool anomaly =
            g_tracker.observe(sample.valid, sample.utilization_permille, now_us);

        ++tick;
        if (tick % kSampleLogEvery == 0) {
            if (sample.valid) {
                std::snprintf(line, sizeof(line),
                              "S %llu used=%lu ceil=%lu util=%lu\r\n",
                              static_cast<unsigned long long>(now_us),
                              static_cast<unsigned long>(sample.used_bytes),
                              static_cast<unsigned long>(sample.ceiling_bytes),
                              static_cast<unsigned long>(sample.utilization_permille));
            } else {
                std::snprintf(line, sizeof(line), "S %llu invalid\r\n",
                              static_cast<unsigned long long>(now_us));
            }
            appendLogLine(line);
        }
        if (anomaly) {
            std::snprintf(line, sizeof(line),
                          "A %llu StreamingMemoryPressure inferred util>=%lu\r\n",
                          static_cast<unsigned long long>(now_us),
                          static_cast<unsigned long>(sample.utilization_permille));
            appendLogLine(line);
        }
        if (g_flush_request.exchange(false, std::memory_order_acq_rel)) {
            g_adapter.service(now_us);
            g_sample_sink.flush();
            last_flush_us = now_us;
        } else if (now_us - last_flush_us >= kFlushIntervalUs) {
            g_adapter.service(now_us);
            g_sample_sink.flush();
            last_flush_us = now_us;
        }
    }
    (void)profile_id;
}

// CORE-050 — prepare the passive diagnostics chain from the INI next to the
// ASI. Fail-closed at every step: anything missing or mismatched leaves the
// runtime Disabled or Blocked and costs one string in the bootstrap log.
void startDiagnostics() noexcept {
    HINSTANCE instance = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(&startDiagnostics),
                           &instance) == 0 ||
        instance == nullptr) {
        g_bootstrap_log.push(vcp::LogLevel::Warning,
                             "Diagnostics disabled: module handle unavailable.");
        return;
    }
    char ini_path[vcp::FileLogSink::kPathCapacity];
    buildIniPath(instance, ini_path);
    if (ini_path[0] == '\0') {
        g_bootstrap_log.push(vcp::LogLevel::Warning,
                             "Diagnostics disabled: ASI path unavailable.");
        return;
    }
    std::string ini_text;
    if (!readIniFile(ini_path, ini_text)) {
        g_bootstrap_log.push(vcp::LogLevel::Info,
                             "Diagnostics disabled: VanillaCorePlus.ini absent.");
        return;
    }
    const auto parsed = vcp::parseConfig(ini_text);
    if (!parsed) {
        g_bootstrap_log.push(vcp::LogLevel::Warning,
                             "Diagnostics blocked: INI rejected by parser.");
        g_diag_state.store(DiagnosticsState::Blocked, std::memory_order_release);
        return;
    }
    const auto& config = parsed.config;
    if (!config.host_build.configured) {
        g_bootstrap_log.push(vcp::LogLevel::Info,
                             "Diagnostics disabled: no [HostBuild] profile.");
        return;
    }
    if (g_host_digest == std::array<std::uint8_t, 32>{}) {
        g_bootstrap_log.push(vcp::LogLevel::Warning,
                             "Diagnostics blocked: host inspection failed.");
        g_diag_state.store(DiagnosticsState::Blocked, std::memory_order_release);
        return;
    }
    if (digestMatches(g_host_digest, config.host_build.expected_sha256) == 0) {
        g_bootstrap_log.push(vcp::LogLevel::Warning,
                             "Diagnostics blocked: host digest mismatch.");
        g_diag_state.store(DiagnosticsState::Blocked, std::memory_order_release);
        return;
    }

    // Accredited: pin the observed fingerprint as the profile. The INI digest
    // was the discriminator; the PE fields come from the same inspection.
    vcp::ExecutableFingerprint observed{};
    observed.machine = vcp::kPeMachineI386;
    observed.pe_timestamp = g_host_pe_timestamp;
    observed.image_size = g_host_image_size;
    observed.sha256 = g_host_digest;
    g_profile.build.name = "gta_sa.exe 1.0 US (INI-accredited)";
    g_profile.build.fingerprint = observed;
    g_profile.profile_id = config.host_build.profile_id;

    vcp::SignatureAccreditation accreditation{true, config.host_build.profile_id};
    g_adapter.configure(config, accreditation);
    // No frame source is accredited in CORE-050: FrameTime stays unavailable
    // and the adapter never observes frames. Streaming is read-only.
    vcp::SourceAvailability sources;
    sources.set(vcp::MetricSource::FrameTime, vcp::SourceState::Unavailable);
    sources.set(vcp::MetricSource::Streaming, vcp::SourceState::ReadOnly);
    g_adapter.attachSources(sources);
    g_tracker.configure(4, 900, 300000000);
    g_diag_profile_id.store(config.host_build.profile_id,
                            std::memory_order_release);

    if (!config.game_diagnostics.enabled) {
        g_bootstrap_log.push(vcp::LogLevel::Info,
                             "Host accredited; diagnostics idle (Enabled=0).");
        g_diag_state.store(DiagnosticsState::AccreditedIdle,
                           std::memory_order_release);
        return;
    }
    if (g_adapter.state() != vcp::AdapterState::Prepared) {
        g_bootstrap_log.push(vcp::LogLevel::Warning,
                             "Diagnostics blocked: adapter not prepared.");
        g_diag_state.store(DiagnosticsState::Blocked, std::memory_order_release);
        return;
    }

    char log_dir[vcp::FileLogSink::kPathCapacity];
    char log_path[vcp::FileLogSink::kPathCapacity];
    DWORD length = GetModuleFileNameA(instance, log_path, sizeof(log_path));
    if (length == 0 || length >= sizeof(log_path)) {
        g_diag_state.store(DiagnosticsState::Blocked, std::memory_order_release);
        return;
    }
    while (length > 0 && log_path[length - 1] != '\\') {
        --length;
    }
    std::memcpy(log_dir, log_path, length);
    std::snprintf(log_dir + length, sizeof(log_dir) - length, "VcpDiagnostics");
    CreateDirectoryA(log_dir, nullptr);
    std::snprintf(log_path + length, sizeof(log_path) - length,
                  "VcpDiagnostics\\diagnostics.log");
    if (!g_sample_sink.open(log_path,
                            config.game_diagnostics.log.max_bytes,
                            config.game_diagnostics.log.rotate_files)) {
        g_bootstrap_log.push(vcp::LogLevel::Warning,
                             "Diagnostics blocked: log file unavailable.");
        g_diag_state.store(DiagnosticsState::Blocked, std::memory_order_release);
        return;
    }

    char header[160];
    std::snprintf(header, sizeof(header),
                  "H vcp core-050 passive source=streaming-only profile=%lu\r\n",
                  static_cast<unsigned long>(config.host_build.profile_id));
    appendLogLine(header);
    g_adapter.attachSink(&g_sample_sink);
    g_adapter.begin(1, vcp::monotonicNowUs(), "core-050");
    g_sample_sink.flush();

    g_stop.store(false, std::memory_order_release);
    try {
        g_sampler = std::thread(samplerLoop, config.host_build.profile_id);
    } catch (...) {
        g_sample_sink.close();
        g_bootstrap_log.push(vcp::LogLevel::Warning,
                             "Diagnostics blocked: sampler thread unavailable.");
        g_diag_state.store(DiagnosticsState::Blocked, std::memory_order_release);
        return;
    }
    g_bootstrap_log.push(vcp::LogLevel::Info,
                         "Host accredited; passive sampling active.");
    g_diag_state.store(DiagnosticsState::Sampling, std::memory_order_release);
}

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

    // CORE-050: passive diagnostics, fully gated, no keys, no hooks. The INI
    // and the accreditation digest decide everything; without them this call
    // is a no-op.
    startDiagnostics();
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

// CORE-050 — runtime diagnostics state (see DiagnosticsState for the values).
extern "C" __declspec(dllexport) std::uint32_t __cdecl
VcpGetDiagnosticsState() noexcept {
    return static_cast<std::uint32_t>(
        g_diag_state.load(std::memory_order_acquire));
}

// Non-zero only when the host build was accredited this session.
extern "C" __declspec(dllexport) std::uint32_t __cdecl
VcpGetNativeSourceProfileId() noexcept {
    return g_diag_profile_id.load(std::memory_order_acquire);
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
    } else if (reason == DLL_PROCESS_DETACH) {
        // Stop the sampler and give it one grace period. The thread performs
        // no loader-lock-requiring work, so a short bounded wait is safe; if
        // the process is terminating hard we still avoid an infinite join.
        g_stop.store(true, std::memory_order_release);
        if (g_sampler.joinable()) {
            const HANDLE handle =
                reinterpret_cast<HANDLE>(g_sampler.native_handle());
            if (WaitForSingleObject(handle, 3000) == WAIT_OBJECT_0) {
                g_sampler.join();
            } else {
                g_sampler.detach();
            }
        }
        g_adapter.close(vcp::monotonicNowUs());
        g_sample_sink.close();
        g_diag_state.store(DiagnosticsState::Disabled, std::memory_order_release);
        g_diag_profile_id.store(0, std::memory_order_release);
    }
    return TRUE;
}

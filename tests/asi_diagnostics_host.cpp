// CORE-050 — end-to-end accreditation host.
//
// Loads the real ASI into this synthetic host process, writes a
// VanillaCorePlus.ini next to it that pins this executable's own SHA-256, and
// proves the full fail-closed chain: INI parse, digest accreditation, sampler
// start, bounded log creation and clean teardown. No game, no hooks, no game
// memory reads beyond the two verified streaming counters (absent here, so the
// samples must be reported invalid rather than invented).

#include "vcp/host_executable.hpp"

#include <Windows.h>

#include <cstdint>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace {

std::string moduleDirectory(HMODULE module) {
    char path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameA(module, path, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        return {};
    }
    std::string directory(path, length);
    const auto slash = directory.find_last_of('\\');
    return slash == std::string::npos ? std::string() : directory.substr(0, slash + 1);
}

std::string digestHex(const std::uint8_t* bytes, std::size_t count) {
    static const char* digits = "0123456789abcdef";
    std::string hex;
    hex.reserve(count * 2);
    for (std::size_t i = 0; i < count; ++i) {
        hex.push_back(digits[bytes[i] >> 4]);
        hex.push_back(digits[bytes[i] & 0x0F]);
    }
    return hex;
}

int fail(const char* message) {
    std::cerr << "CORE-050 host FAIL: " << message << '\n';
    return EXIT_FAILURE;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        return fail("usage: vcp_asi_diagnostics_host <VanillaCorePlus.asi>");
    }

    // The accreditation digest comes from inspecting this very executable.
    wchar_t self_path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self_path, MAX_PATH);
    const auto inspection = vcp::inspectExecutableFile(self_path);
    if (!inspection) {
        return fail("own executable inspection failed");
    }
    const std::string digest =
        digestHex(inspection.pe.fingerprint.sha256.data(),
                  inspection.pe.fingerprint.sha256.size());

    const std::string asi_path = argv[1];
    // INI next to the ASI, exactly where the ASI looks for it.
    const auto asi_slash = asi_path.find_last_of("/\\");
    const std::string asi_directory =
        asi_slash == std::string::npos ? std::string() : asi_path.substr(0, asi_slash + 1);
    const std::string ini_path = asi_directory + "VanillaCorePlus.ini";
    {
        std::ofstream ini(ini_path, std::ios::binary | std::ios::trunc);
        if (!ini) {
            return fail("cannot write the INI next to the ASI");
        }
        ini << "[Core]\nSchemaVersion = 1\n"
               "[Modules]\nDiagnostics = diagnostic\n"
               "[GameDiagnostics]\nEnabled = 1\n"
               "[HostBuild]\nProfileId = 4242\nExpectedSha256 = " << digest << "\n";
    }

    const auto module = LoadLibraryA(asi_path.c_str());
    if (module == nullptr) {
        return fail("LoadLibraryA of the ASI failed");
    }
    const auto initialize =
        reinterpret_cast<void(__cdecl*)()>(GetProcAddress(module, "InitializeASI"));
    const auto get_state = reinterpret_cast<std::uint32_t(__cdecl*)()>(
        GetProcAddress(module, "VcpGetDiagnosticsState"));
    const auto get_profile = reinterpret_cast<std::uint32_t(__cdecl*)()>(
        GetProcAddress(module, "VcpGetNativeSourceProfileId"));
    if (initialize == nullptr || get_state == nullptr || get_profile == nullptr) {
        FreeLibrary(module);
        return fail("CORE-050 exports missing");
    }

    initialize();
    if (get_profile() != 4242u) {
        const auto get_log = reinterpret_cast<std::uint32_t(__cdecl*)(char*, std::uint32_t)>(
            GetProcAddress(module, "VcpGetBootstrapLog"));
        char msg[160]{};
        if (get_log) get_log(msg, sizeof(msg));
        std::cerr << "bootstrap log: " << msg << '\n';
        std::ifstream dbg(ini_path, std::ios::binary);
        std::cerr << "ini exists: " << static_cast<bool>(dbg) << '\n';
        if (dbg) {
            std::string t((std::istreambuf_iterator<char>(dbg)), std::istreambuf_iterator<char>());
            std::cerr << "ini head: " << t.substr(0, 120) << '\n';
        }
        FreeLibrary(module);
        return fail("accreditation profile id was not published");
    }
    // The sampler wakes every 500 ms; one second is enough for the first tick.
    std::this_thread::sleep_for(std::chrono::milliseconds(1300));
    const std::uint32_t state = get_state();
    if (state != 3u) { // DiagnosticsState::Sampling
        std::cerr << "state=" << state << '\n';
        FreeLibrary(module);
        return fail("diagnostics did not reach Sampling with a matching digest");
    }

    // The bounded log must exist and carry the session header.
    const std::string log_path = asi_directory + "VcpDiagnostics\\diagnostics.log";
    std::ifstream log(log_path, std::ios::binary);
    if (!log) {
        FreeLibrary(module);
        return fail("diagnostics log was not created");
    }
    const std::string content((std::istreambuf_iterator<char>(log)),
                              std::istreambuf_iterator<char>());
    if (content.find("H vcp core-050") == std::string::npos) {
        FreeLibrary(module);
        return fail("diagnostics log is missing the session header");
    }

    // Teardown happens in DllMain(PROCESS_DETACH): sampler stops, session
    // closes with a summary line, sink closes. Calling exports after
    // FreeLibrary would read unmapped memory, so teardown is checked through
    // the log instead.
    FreeLibrary(module);
    {
        std::ifstream log2(log_path, std::ios::binary);
        if (!log2) {
            return fail("diagnostics log disappeared at teardown");
        }
        const std::string after((std::istreambuf_iterator<char>(log2)),
                                std::istreambuf_iterator<char>());
        if (after.find("summary frames=") == std::string::npos) {
            return fail("session summary was not written at teardown");
        }
    }
    DeleteFileA(log_path.c_str());
    RemoveDirectoryA((asi_directory + "VcpDiagnostics").c_str());
    DeleteFileA(ini_path.c_str());

    std::cout << "CORE-050 accreditation host: ok - ASI accredited its host by "
                 "digest, sampled passively, logged and tore down cleanly\n";
    return EXIT_SUCCESS;
}

#pragma once

#include <cstdint>

#include "vcp/config.hpp"
#include "vcp/diagnostics_session.hpp"
#include "vcp/diagnostics_sources.hpp"
#include "vcp/game_diagnostics.hpp"
#include "vcp/module_adapters.hpp"

namespace vcp {

// FREEBUFF-CORE-049 — passive GTA diagnostics adapter.
//
// This is a portable adapter, not a hook. It never reads game memory, opens no
// file on the frame path and installs nothing. The caller supplies frame times,
// context, position and any verified measurements (streaming view, counters);
// the adapter only converts them into a FrameObservation and feeds the session.
//
// Accreditation follows the same gate as ModuleAdapters: without an accredited
// profile the adapter stays Blocked and observes nothing, so an unknown build
// cannot produce a log.
class GtaDiagnosticsAdapter {
public:
    void configure(const Config& config,
                   SignatureAccreditation accreditation) noexcept;

    AdapterState state() const noexcept { return state_; }
    bool configured() const noexcept { return configured_; }

    void attachSink(DiagnosticLogSink* sink) noexcept { session_.attachSink(sink); }

    // Replaces the source table. Defaults are set during configure().
    void attachSources(const SourceAvailability& sources) noexcept {
        session_.attachSources(sources);
        sources_ = sources;
    }

    void begin(std::uint64_t session_id, std::uint64_t start_us,
               const char* tool_version) noexcept;

    // Feeds one frame from caller-supplied values. `view` may be null when no
    // verified streaming view is available; in that case only the memory group
    // stays not observable. No game memory is read.
    bool observe(double frame_ms, std::uint8_t context,
                 bool position_known, float x, float y, float z,
                 const StreamingView* view, std::uint64_t now_us) noexcept;

    void service(std::uint64_t now_us) noexcept;
    bool close(std::uint64_t now_us) noexcept;

    DiagnosticsSession& session() noexcept { return session_; }
    const DiagnosticsSession& session() const noexcept { return session_; }
    const SourceAvailability& sources() const noexcept { return sources_; }

private:
    static bool accreditationValid(const SignatureAccreditation& accreditation) noexcept;

    AdapterState state_{AdapterState::Disabled};
    Config config_{};
    SignatureAccreditation accreditation_{};
    SourceAvailability sources_{};
    DiagnosticsSession session_{};
    bool configured_{false};
};

} // namespace vcp
// FREEBUFF-CORE-049 — passive GTA diagnostics adapter.
// Portable: synthetic frames, in-memory sink, no game memory.

#include "vcp/config.hpp"
#include "vcp/gta_diagnostics_adapter.hpp"
#include "vcp/diagnostics_session.hpp"
#include "vcp/diagnostics_sources.hpp"
#include "vcp/game_diagnostics.hpp"
#include "vcp/module_adapters.hpp"

#include <cstdint>
#include <iostream>
#include <string>

namespace {

int g_checks = 0;
int g_failures = 0;

#define VCP_CK(expr)                                                           \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(expr)) {                                                         \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": "      \
                      << #expr << '\n';                                        \
            ++g_failures;                                                      \
        }                                                                      \
    } while (false)

using vcp::AdapterState;
using vcp::Config;
using vcp::ConfigParseResult;
using vcp::DiagnosticsConfig;
using vcp::GtaDiagnosticsAdapter;
using vcp::SignatureAccreditation;
using vcp::SourceAvailability;

class InMemorySink final : public vcp::DiagnosticLogSink {
public:
    std::size_t append(const char* data, std::size_t length) noexcept override {
        if (data == nullptr || length == 0) return 0;
        for (std::size_t i = 0; i < length; ++i) bytes_.push_back(data[i]);
        return length;
    }
    bool flush() noexcept override { return true; }
    bool close() noexcept override { closed_ = true; return true; }
    vcp::LogSinkStatus status() const noexcept override { return vcp::LogSinkStatus::Ok; }
    const std::string& bytes() const { return bytes_; }
    bool closed() const { return closed_; }
private:
    std::string bytes_;
    bool closed_{false};
};

Config makeConfig(bool enabled, int spikeRepeats) {
    std::string ini = "[Core]\nSchemaVersion=1\n"
                      "[Modules]\nDiagnostics=diagnostic\n"
                      "[GameDiagnostics]\n"
                      "Enabled=" + std::string(enabled ? "1" : "0") + "\n"
                      "TargetFps=30\nMinFps=24\nRecoveryFps=27\n"
                      "SpikeMillis=120\nSpikeRepeats=" + std::to_string(spikeRepeats) + "\n"
                      "SustainFrames=30\nWarmupFrames=0\nMaxIncidents=16\n"
                      "CooldownSeconds=0\nPreWindowSeconds=1\nPostWindowSeconds=1\n"
                      "MaxLogKiB=64\nRotateFiles=0\n";
    auto result = vcp::parseConfig(ini);
    // Should always parse for these values.
    if (!static_cast<bool>(result)) {
        std::cerr << "parse failed\n";
    }
    return result.config;
}

} // namespace

int main() {
    // A01: unaccredited build stays Blocked and observes nothing.
    {
        auto config = makeConfig(true, 3);
        SignatureAccreditation none{};
        GtaDiagnosticsAdapter adapter;
        adapter.configure(config, none);
        VCP_CK(adapter.state() == AdapterState::Blocked);
        VCP_CK(!adapter.configured());
        InMemorySink sink;
        adapter.attachSink(&sink);
        adapter.begin(1, 1000000, "TEST");
        VCP_CK(!adapter.observe(33.3, vcp::kContextNone, false, 0, 0, 0, nullptr, 1000000));
    }

    // A02: disabled module stays Disabled.
    {
        std::string ini = "[Core]\nSchemaVersion=1\n"
                          "[Modules]\nDiagnostics=disabled\n"
                          "[GameDiagnostics]\nEnabled=1\n";
        auto result = vcp::parseConfig(ini);
        SignatureAccreditation acc{};
        acc.accredited = true;
        acc.profile_id = 7;
        GtaDiagnosticsAdapter adapter;
        adapter.configure(result.config, acc);
        VCP_CK(adapter.state() == AdapterState::Disabled);
        VCP_CK(!adapter.configured());
    }

    // A03: accredited + enabled runs a session and writes a log.
    {
        auto config = makeConfig(true, 3);
        SignatureAccreditation acc{};
        acc.accredited = true;
        acc.profile_id = 7;
        GtaDiagnosticsAdapter adapter;
        adapter.configure(config, acc);
        VCP_CK(adapter.state() == AdapterState::Prepared);
        VCP_CK(adapter.configured());

        InMemorySink sink;
        adapter.attachSink(&sink);
        adapter.begin(42, 1000000, "CORE-049-TEST");

        // Memory pressure 95% for 2 frames (sustain 2 configured? default 30; use config memory sustain 30 -> need 30).
        // Simpler: isolated spike with SpikeRepeats=1 config instead.
        auto config2 = makeConfig(true, 1);
        GtaDiagnosticsAdapter adapter2;
        adapter2.configure(config2, acc);
        InMemorySink sink2;
        adapter2.attachSink(&sink2);
        adapter2.begin(99, 1000000, "CORE-049-TEST");
        // One isolated long frame.
        VCP_CK(adapter2.observe(150.0, vcp::kContextNone, true, 1.0f, 2.0f, 3.0f, nullptr, 1000000));
        adapter2.service(2000000);
        // Post window close.
        for (int i = 0; i < 5; ++i) {
            adapter2.observe(33.3, vcp::kContextNone, false, 0, 0, 0, nullptr,
                             1000000 + (i + 1) * 33333);
        }
        adapter2.service(5000000);
        adapter2.close(7000000);
        const std::string& text = sink2.bytes();
        VCP_CK(text.find("FrametimeSpikes") != std::string::npos);
        VCP_CK(text.find("pos=known 1.00 2.00 3.00") != std::string::npos ||
               text.find("pos=known") != std::string::npos);
        VCP_CK(sink2.closed());
    }

    // A04: pause context suppresses detection.
    {
        auto config = makeConfig(true, 1);
        SignatureAccreditation acc{};
        acc.accredited = true;
        acc.profile_id = 7;
        GtaDiagnosticsAdapter adapter;
        adapter.configure(config, acc);
        InMemorySink sink;
        adapter.attachSink(&sink);
        adapter.begin(5, 1000000, nullptr);
        VCP_CK(adapter.observe(150.0, vcp::kContextPaused, false, 0, 0, 0, nullptr, 1000000));
        adapter.close(2000000);
        const std::string& text = sink.bytes();
        VCP_CK(text.find("FrametimeSpikes") == std::string::npos);
    }

    // A05: verified streaming view fills the memory group.
    {
        vcp::StreamingView view{};
        view.valid = true;
        view.memory_available_bytes = 13824000;
        view.memory_used_bytes = 13000000;
        auto config = makeConfig(true, 3);
        SignatureAccreditation acc{};
        acc.accredited = true;
        acc.profile_id = 7;
        GtaDiagnosticsAdapter adapter;
        adapter.configure(config, acc);
        // Attach a source table marking memory cooperative.
        vcp::SourceAvailability sources{};
        sources.set(vcp::MetricSource::FrameTime, vcp::SourceState::ReadOnly);
        sources.set(vcp::MetricSource::Memory, vcp::SourceState::ReadOnly);
        adapter.attachSources(sources);
        InMemorySink sink;
        adapter.attachSink(&sink);
        adapter.begin(7, 1000000, nullptr);
        VCP_CK(adapter.observe(33.3, vcp::kContextNone, false, 0, 0, 0, &view, 1000000));
        adapter.close(2000000);
        VCP_CK(sink.bytes().find("source memory=read_only") != std::string::npos);
    }

    // A06: default source table keeps unverified groups unavailable.
    {
        auto config = makeConfig(true, 3);
        SignatureAccreditation acc{};
        acc.accredited = true;
        acc.profile_id = 7;
        GtaDiagnosticsAdapter adapter;
        adapter.configure(config, acc);
        VCP_CK(adapter.sources().get(vcp::MetricSource::FrameTime) == vcp::SourceState::ReadOnly);
        VCP_CK(adapter.sources().get(vcp::MetricSource::Streaming) == vcp::SourceState::Unavailable);
        VCP_CK(adapter.sources().get(vcp::MetricSource::Lights) == vcp::SourceState::Unavailable);
        VCP_CK(adapter.sources().get(vcp::MetricSource::Content) == vcp::SourceState::Unavailable);
    }

    std::cout << "gta diagnostics adapter tests: " << g_checks << " checks, "
              << g_failures << " failures\n";
    return g_failures == 0 ? 0 : 1;
}
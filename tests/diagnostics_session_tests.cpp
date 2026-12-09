// FREEBUFF-CORE-048 — diagnostic session, bounded log, rotation and reuse.
// Portable and deterministic: synthetic frames, in-memory and temp-file sinks.

#include "vcp/config.hpp"
#include "vcp/diagnostics_session.hpp"
#include "vcp/diagnostics_sources.hpp"
#include "vcp/game_diagnostics.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {

int g_checks = 0;
int g_failures = 0;

#define VCP_CK(expression)                                                     \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(expression)) {                                                   \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": "      \
                      << #expression << '\n';                                  \
            ++g_failures;                                                      \
        }                                                                      \
    } while (false)

using vcp::DiagnosticLogSink;
using vcp::DiagnosticsConfig;
using vcp::DiagnosticsLogConfig;
using vcp::DiagnosticsSession;
using vcp::FileLogSink;
using vcp::FrameObservation;
using vcp::IncidentKind;

constexpr double kSteadyMs = 1000.0 / 30.0;
constexpr std::uint32_t kStepUs = 33333;

class InMemorySink final : public DiagnosticLogSink {
public:
    std::size_t append(const char* data, std::size_t length) noexcept override {
        if (data == nullptr || length == 0) {
            return 0;
        }
        for (std::size_t i = 0; i < length; ++i) {
            bytes_.push_back(data[i]);
        }
        return length;
    }
    bool flush() noexcept override { return true; }
    bool close() noexcept override { closed_ = true; return true; }
    vcp::LogSinkStatus status() const noexcept override { return vcp::LogSinkStatus::Ok; }
    const std::string& bytes() const { return bytes_; }
    bool closed() const { return closed_; }
    void reset() { bytes_.clear(); closed_ = false; }
private:
    std::string bytes_;
    bool closed_{false};
};

DiagnosticsConfig smallConfig() {
    DiagnosticsConfig config{};
    config.warmup_frames = 0;
    config.cooldown_us = 0;
    config.post_window_us = 100000;
    config.pre_window_us = 100000;
    config.memory_sustain_frames = 2;
    config.memory_pressure_percent = 90;
    config.max_incidents = 16;
    return config;
}

FrameObservation memoryObs(std::uint64_t bytes, std::uint64_t budget) {
    FrameObservation observation{};
    observation.memory_known = true;
    observation.stream_bytes = bytes;
    observation.stream_budget_bytes = budget;
    return observation;
}

std::filesystem::path tempPath(const char* tag) {
    static int counter = 0;
    ++counter;
    return std::filesystem::temp_directory_path() /
           ("vcp048_" + std::to_string(counter) + "_" + tag);
}

} // namespace

int main() {
    // S01: log config validation.
    {
        DiagnosticsLogConfig good{};
        VCP_CK(vcp::validLogConfig(good));
        DiagnosticsLogConfig bad1{};
        bad1.max_bytes = 10;
        VCP_CK(!vcp::validLogConfig(bad1));
        DiagnosticsLogConfig bad2{};
        bad2.rotate_files = 9;
        VCP_CK(!vcp::validLogConfig(bad2));
        DiagnosticsLogConfig bad3{};
        bad3.pending_capacity = 10;
        VCP_CK(!vcp::validLogConfig(bad3));
    }

    // S02: session writes header and an incident to an in-memory sink.
    {
        DiagnosticsSession session;
        VCP_CK(session.configure(smallConfig(), DiagnosticsLogConfig{}));
        InMemorySink sink;
        session.attachSink(&sink);
        session.attachSources(vcp::SourceAvailability{});
        session.begin(42, 1000000, "CORE-048-TEST");
        // Memory pressure: 95% for 2 frames.
        for (int i = 0; i < 2; ++i) {
            FrameObservation extra = memoryObs(95, 100);
            extra.now_us = (i + 1) * kStepUs + 1000000;
            extra.frame_ms = kSteadyMs;
            session.observe(extra);
        }
        session.service(2000000);
        // Let the post window close.
        for (int i = 0; i < 5; ++i) {
            FrameObservation extra = memoryObs(10, 100);
            extra.now_us = (10 + i) * kStepUs + 1000000;
            extra.frame_ms = kSteadyMs;
            session.observe(extra);
        }
        session.service(5000000);
        VCP_CK(session.summary().incidents_written >= 1);
        session.close(7000000);
        const std::string& text = sink.bytes();
        VCP_CK(text.find("VanillaCorePlus diagnostics") != std::string::npos);
        VCP_CK(text.find("MemoryPressure") != std::string::npos);
        VCP_CK(text.find("source memory=unavailable") != std::string::npos);
        VCP_CK(text.find("summary incidents=") != std::string::npos);
        VCP_CK(sink.closed());
    }

    // S03: frame path does not write; only service/close writes.
    {
        DiagnosticsSession session;
        VCP_CK(session.configure(smallConfig(), DiagnosticsLogConfig{}));
        InMemorySink sink;
        session.attachSink(&sink);
        session.begin(7, 1000000, nullptr);
        std::size_t before = sink.bytes().size();
        for (int i = 0; i < 10; ++i) {
            FrameObservation extra = memoryObs(10, 100);
            extra.now_us = (i + 1) * kStepUs + 1000000;
            extra.frame_ms = kSteadyMs;
            session.observe(extra);
        }
        VCP_CK(sink.bytes().size() == before);
        session.close(2000000);
        VCP_CK(sink.bytes().size() > before);
    }

    // S04: FileLogSink rotation on a real temp file.
    {
        auto path = tempPath("rot.log");
        std::filesystem::remove_all(path);
        std::filesystem::remove_all(path.string() + ".1");
        FileLogSink sink;
        VCP_CK(sink.open(path.string().c_str(), 512, 2));
        std::string chunk(200, 'a');
        VCP_CK(sink.append(chunk.c_str(), chunk.size()) == chunk.size());
        VCP_CK(sink.append(chunk.c_str(), chunk.size()) == chunk.size());
        VCP_CK(sink.append(chunk.c_str(), chunk.size()) == chunk.size());
        sink.flush();
        sink.close();
        VCP_CK(std::filesystem::exists(path) || std::filesystem::exists(path.string() + ".1"));
        // At least one rotated file should exist.
        bool rotated = std::filesystem::exists(path.string() + ".1") ||
                       std::filesystem::exists(path.string() + ".2");
        VCP_CK(rotated);
        std::filesystem::remove_all(path);
        std::filesystem::remove_all(path.string() + ".1");
        std::filesystem::remove_all(path.string() + ".2");
    }

    // S05: I/O failure accounting with a sink that refuses bytes.
    {
        class FailingSink final : public DiagnosticLogSink {
        public:
            std::size_t append(const char*, std::size_t) noexcept override { return 0; }
            bool flush() noexcept override { return false; }
            bool close() noexcept override { return true; }
            vcp::LogSinkStatus status() const noexcept override { return vcp::LogSinkStatus::Failed; }
        } sink;
        DiagnosticsSession session;
        VCP_CK(session.configure(smallConfig(), DiagnosticsLogConfig{}));
        session.attachSink(&sink);
        session.begin(9, 1000000, nullptr);
        (void)session.close(2000000);
        VCP_CK(session.summary().bytes_dropped > 0 || session.summary().blocks_refused > 0);
        VCP_CK(session.summary().closed);
    }

    // S06: long session reuses the 16 slots instead of dropping incidents.
    {
        DiagnosticsSession session;
        VCP_CK(session.configure(smallConfig(), DiagnosticsLogConfig{}));
        InMemorySink sink;
        session.attachSink(&sink);
        session.begin(1, 1000000, nullptr);
        const std::uint64_t budget = 100;
        std::uint64_t now = 1000000;
        for (int episode = 0; episode < 25; ++episode) {
            // Pressure for 3 frames.
            for (int i = 0; i < 3; ++i) {
                FrameObservation extra = memoryObs(95, budget);
                extra.now_us = now;
                extra.frame_ms = kSteadyMs;
                session.observe(extra);
                now += kStepUs;
            }
            // Recovery for 6 frames.
            for (int i = 0; i < 6; ++i) {
                FrameObservation extra = memoryObs(10, budget);
                extra.now_us = now;
                extra.frame_ms = kSteadyMs;
                session.observe(extra);
                now += kStepUs;
            }
            session.service(now);
        }
        session.close(now + 1000000);
        VCP_CK(session.recorder().summary().incidents_dropped == 0);
        VCP_CK(session.summary().incidents_released > 0);
    }

    // S07: pause frames are suppressed but still counted.
    {
        DiagnosticsSession session;
        VCP_CK(session.configure(smallConfig(), DiagnosticsLogConfig{}));
        InMemorySink sink;
        session.attachSink(&sink);
        session.begin(2, 1000000, nullptr);
        FrameObservation extra{};
        extra.now_us = 1000000;
        extra.frame_ms = kSteadyMs;
        extra.context = vcp::kContextPaused;
        session.observe(extra);
        VCP_CK(session.summary().frames == 1);
        VCP_CK(session.recorder().summary().frames_suppressed == 1);
        session.close(2000000);
        VCP_CK(session.summary().closed);
    }

    // S08: close is idempotent and safe with a null sink.
    {
        DiagnosticsSession session;
        VCP_CK(session.configure(smallConfig(), DiagnosticsLogConfig{}));
        session.begin(3, 1000000, nullptr);
        VCP_CK(session.close(2000000));
        VCP_CK(session.close(3000000)); // idempotent
        VCP_CK(session.summary().closed);
    }

    // S09: INI [GameDiagnostics] parsing.
    {
        std::string_view ini = "[Core]\nSchemaVersion=1\n"
                               "[GameDiagnostics]\n"
                               "Enabled=1\n"
                               "TargetFps=30\n"
                               "MinFps=24\n"
                               "MaxLogKiB=4\n"
                               "RotateFiles=2\n";
        auto result = vcp::parseConfig(ini);
        VCP_CK(static_cast<bool>(result));
        VCP_CK(result.config.game_diagnostics.enabled);
        VCP_CK(result.config.game_diagnostics.log.max_bytes == 4 * 1024);
        VCP_CK(result.config.game_diagnostics.log.rotate_files == 2);

        // Duplicate key rejected.
        std::string_view dup = "[Core]\nSchemaVersion=1\n"
                               "[GameDiagnostics]\nEnabled=1\nEnabled=0\n";
        auto r2 = vcp::parseConfig(dup);
        VCP_CK(!static_cast<bool>(r2));

        // Invalid value rejected.
        std::string_view bad = "[Core]\nSchemaVersion=1\n"
                               "[GameDiagnostics]\nEnabled=2\n";
        auto r3 = vcp::parseConfig(bad);
        VCP_CK(!static_cast<bool>(r3));

        // Disabled by default when section absent.
        std::string_view minimal = "[Core]\nSchemaVersion=1\n";
        auto r4 = vcp::parseConfig(minimal);
        VCP_CK(static_cast<bool>(r4));
        VCP_CK(!r4.config.game_diagnostics.enabled);
    }

    // S10: verified streaming view maps to memory observation.
    {
        vcp::StreamingView view{};
        view.valid = true;
        view.memory_available_bytes = 13824000;
        view.memory_used_bytes = 13500000;
        FrameObservation obs = vcp::makeStreamingObservation(view, kSteadyMs, 12345);
        VCP_CK(obs.memory_known);
        VCP_CK(obs.stream_budget_bytes == 13824000);
        VCP_CK(obs.stream_bytes == 13500000);
        VCP_CK(!obs.streaming_known);
        vcp::StreamingView invalid{};
        FrameObservation obs2 = vcp::makeStreamingObservation(invalid, kSteadyMs, 12345);
        VCP_CK(!obs2.memory_known);
    }

    std::cout << "diagnostics session tests: " << g_checks << " checks, "
              << g_failures << " failures\\n";
    return g_failures == 0 ? 0 : 1;
}

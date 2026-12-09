#include "vcp/diagnostics_sources.hpp"

#include <cstdio>
#include <cstring>

namespace vcp {

const char* metricSourceName(MetricSource source) noexcept {
    switch (source) {
    case MetricSource::FrameTime: return "frametime";
    case MetricSource::Streaming: return "streaming";
    case MetricSource::Memory: return "memory";
    case MetricSource::Limits: return "limits";
    case MetricSource::IoWait: return "io_wait";
    case MetricSource::Lights: return "lights";
    case MetricSource::Content: return "content";
    case MetricSource::Count: break;
    }
    return "unknown";
}

const char* sourceStateName(SourceState state) noexcept {
    switch (state) {
    case SourceState::Unavailable: return "unavailable";
    case SourceState::ReadOnly: return "read_only";
    case SourceState::Cooperative: return "cooperative";
    }
    return "unavailable";
}

void SourceAvailability::set(MetricSource source, SourceState state) noexcept {
    const auto index = static_cast<std::size_t>(source);
    if (index >= states.size()) {
        return;
    }
    states[index] = state;
}

SourceState SourceAvailability::get(MetricSource source) const noexcept {
    const auto index = static_cast<std::size_t>(source);
    if (index >= states.size()) {
        return SourceState::Unavailable;
    }
    return states[index];
}

FrameObservation makeStreamingObservation(const StreamingView& view, double frame_ms,
                                          std::uint64_t now_us) noexcept {
    FrameObservation observation{};
    observation.now_us = now_us;
    observation.frame_ms = frame_ms;
    if (!view.valid) {
        return observation;
    }
    observation.memory_known = true;
    observation.stream_bytes = view.memory_used_bytes;
    observation.stream_budget_bytes = view.memory_available_bytes;
    // Streaming queue depth, limits, lights and content are not given by this
    // view: no accredited semantic exists for them yet.
    return observation;
}

std::size_t writeSourceReport(const SourceAvailability& sources, char* out,
                              std::size_t capacity) noexcept {
    struct Writer {
        char* out{nullptr};
        std::size_t capacity{0};
        std::size_t used{0};
        void print(const char* text, std::size_t length) noexcept {
            if (out != nullptr && used + length < capacity) {
                std::memcpy(out + used, text, length);
            }
            used += length;
        }
    } writer{out, capacity, 0};

    for (std::size_t index = 0; index < static_cast<std::size_t>(MetricSource::Count);
         ++index) {
        const auto source = static_cast<MetricSource>(index);
        char buffer[96];
        const int written = std::snprintf(buffer, sizeof(buffer),
                                         "source %s=%s\\n",
                                         metricSourceName(source),
                                         sourceStateName(sources.get(source)));
        if (written <= 0) {
            continue;
        }
        writer.print(buffer, static_cast<std::size_t>(written));
    }
    if (out != nullptr && capacity > 0) {
        out[writer.used < capacity ? writer.used : capacity - 1] = static_cast<char>(0);
    }
    return writer.used;
}

} // namespace vcp

#include "vcp/gta_diagnostics_adapter.hpp"

#include <cstring>

namespace vcp {

bool GtaDiagnosticsAdapter::accreditationValid(
    const SignatureAccreditation& accreditation) noexcept {
    return accreditation.accredited && accreditation.profile_id != 0;
}

void GtaDiagnosticsAdapter::configure(const Config& config,
                                      SignatureAccreditation accreditation) noexcept {
    config_ = config;
    accreditation_ = accreditation;

    const auto mode = config.mode(ModuleId::Diagnostics);
    if (mode == ModuleMode::Disabled) {
        state_ = AdapterState::Disabled;
        configured_ = false;
        return;
    }
    if (!accreditationValid(accreditation)) {
        state_ = AdapterState::Blocked;
        configured_ = false;
        return;
    }

    state_ = AdapterState::Prepared;

    if (!config.game_diagnostics.enabled) {
        configured_ = false;
        return;
    }

    configured_ = session_.configure(config.game_diagnostics.thresholds,
                                    config.game_diagnostics.log);
    if (!configured_) {
        return;
    }

    // Default source table: frame time is always available to the adapter
    // (wall clock of the caller), the rest stays unavailable until a verified
    // source or a cooperative module supplies it.
    sources_ = SourceAvailability{};
    sources_.set(MetricSource::FrameTime, SourceState::ReadOnly);
    session_.attachSources(sources_);
}

void GtaDiagnosticsAdapter::begin(std::uint64_t session_id, std::uint64_t start_us,
                                  const char* tool_version) noexcept {
    if (!configured_ || state_ == AdapterState::Disabled ||
        state_ == AdapterState::Blocked) {
        return;
    }
    session_.begin(session_id, start_us, tool_version);
}

bool GtaDiagnosticsAdapter::observe(double frame_ms, std::uint8_t context,
                                   bool position_known, float x, float y, float z,
                                   const StreamingView* view,
                                   std::uint64_t now_us) noexcept {
    if (!configured_ || state_ == AdapterState::Disabled ||
        state_ == AdapterState::Blocked) {
        return false;
    }

    FrameObservation observation{};
    observation.now_us = now_us;
    observation.frame_ms = frame_ms;
    observation.context = context;
    observation.position_known = position_known;
    observation.x = x;
    observation.y = y;
    observation.z = z;

    if (view != nullptr && view->valid) {
        observation.memory_known = true;
        observation.stream_bytes = view->memory_used_bytes;
        observation.stream_budget_bytes = view->memory_available_bytes;
    }

    return session_.observe(observation);
}

void GtaDiagnosticsAdapter::service(std::uint64_t now_us) noexcept {
    if (!configured_) {
        return;
    }
    session_.service(now_us);
}

bool GtaDiagnosticsAdapter::close(std::uint64_t now_us) noexcept {
    if (!configured_) {
        return true;
    }
    return session_.close(now_us);
}

} // namespace vcp
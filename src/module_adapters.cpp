#include "vcp/module_adapters.hpp"

namespace vcp {

bool ModuleAdapters::accreditationValid(const SignatureAccreditation& accreditation) noexcept {
    return accreditation.accredited && accreditation.profile_id != 0;
}

AdapterState ModuleAdapters::decide(ModuleMode mode,
                                    const SignatureAccreditation& accreditation) noexcept {
    if (mode == ModuleMode::Disabled) {
        return AdapterState::Disabled;
    }
    if (!accreditationValid(accreditation)) {
        return AdapterState::Blocked;
    }
    return mode == ModuleMode::Active ? AdapterState::Active : AdapterState::Prepared;
}

void ModuleAdapters::configure(const Config& config,
                               SignatureAccreditation accreditation) noexcept {
    config_ = config;
    accreditation_ = accreditation;

    frame_rate_.state = decide(config.mode(ModuleId::FramePacing), accreditation);
    timer_.state = decide(config.mode(ModuleId::GameTimer), accreditation);
    streaming_.state = decide(config.mode(ModuleId::Streaming), accreditation);
    limits_.state = decide(config.mode(ModuleId::Limits), accreditation);

    limit_configured_ = limit_.configure(config_.limits.original_capacity,
                                         config_.limits.element_size_bytes);
}

FrameRateScale ModuleAdapters::frameRateScale(double time_step) noexcept {
    if (frame_rate_.state != AdapterState::Active) {
        return FrameRateScale{};
    }
    return makeFrameRateScale(time_step);
}

bool ModuleAdapters::advanceClock(double frame_ms) noexcept {
    if (timer_.state != AdapterState::Active) {
        return false;
    }
    return clock_.advance(frame_ms) == GameClockStatus::Ok;
}

StreamingBudget ModuleAdapters::budget() const noexcept {
    if (streaming_.state != AdapterState::Active) {
        return StreamingBudget{};
    }
    return planStreamingBudget(config_.streaming);
}

CapacityStatus ModuleAdapters::expandLimit(CapacityAllocator allocator,
                                           void* context) noexcept {
    if (limits_.state != AdapterState::Active || !limit_configured_) {
        return CapacityStatus::NotConfigured;
    }
    return limit_.expand(config_.limits.requested_capacity,
                         config_.limits.available_bytes, allocator, context);
}

} // namespace vcp

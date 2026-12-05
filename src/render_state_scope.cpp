#include "vcp/render_state_scope.hpp"

namespace vcp {

bool isMutableRenderState(RenderStateId state) noexcept {
    switch (state) {
    case RenderStateId::AlphaTestFunction:
    case RenderStateId::AlphaTestReference:
    case RenderStateId::ZWrite:
    case RenderStateId::ZTestFunction:
    case RenderStateId::CullMode:
    case RenderStateId::TextureFilter:
        return true;
    case RenderStateId::BlendEnable:
    case RenderStateId::ScissorRect:
    case RenderStateId::Viewport:
    case RenderStateId::HudVertexAlpha:
    case RenderStateId::Count:
        return false;
    }
    return false;
}

RenderStateScope::~RenderStateScope() {
    if (active_) {
        restore();
    }
}

bool RenderStateScope::configure(const RenderStateId* states, std::size_t count) noexcept {
    if (states == nullptr || count == 0 || count > kMaxStates) {
        return false;
    }
    for (std::size_t i = 0; i < count; ++i) {
        if (!isMutableRenderState(states[i])) {
            return false;
        }
        for (std::size_t j = 0; j < i; ++j) {
            if (states[j] == states[i]) {
                return false;
            }
        }
    }
    for (std::size_t i = 0; i < count; ++i) {
        states_[i] = states[i];
        saved_[i] = RenderStateValue{};
    }
    for (std::size_t i = count; i < kMaxStates; ++i) {
        states_[i] = RenderStateId::Count;
        saved_[i] = RenderStateValue{};
    }
    count_ = count;
    configured_ = true;
    active_ = false;
    sink_ = nullptr;
    return true;
}

bool RenderStateScope::begin(RenderStateSink& sink,
                            const AlphaTestSettings& settings) noexcept {
    if (!configured_ || active_) {
        return false;
    }

    for (std::size_t i = 0; i < count_; ++i) {
        RenderStateValue value{};
        if (!sink.read(states_[i], value)) {
            return false; // nothing written yet: fail without side effects
        }
        saved_[i] = value;
    }

    sink_ = &sink;
    active_ = true;

    if (!apply(false, settings)) {
        // Roll back whatever the preset already changed, then stay inactive.
        for (std::size_t i = 0; i < count_; ++i) {
            (void)sink_->write(states_[i], saved_[i]);
        }
        active_ = false;
        sink_ = nullptr;
        return false;
    }
    return true;
}

bool RenderStateScope::beginSecondPass(const AlphaTestSettings& settings) noexcept {
    if (!active_) {
        return false;
    }
    if (!apply(true, settings)) {
        // A half-applied second pass is worse than no pass: restore everything.
        restore();
        return false;
    }
    return true;
}

bool RenderStateScope::apply(bool second_pass,
                            const AlphaTestSettings& settings) noexcept {
    for (std::size_t i = 0; i < count_; ++i) {
        RenderStateValue value{};
        bool needed = false;
        switch (states_[i]) {
        case RenderStateId::AlphaTestFunction:
            value.value = static_cast<int>(second_pass ? AlphaTestFunction::Less
                                                      : AlphaTestFunction::GreaterEqual);
            needed = true;
            break;
        case RenderStateId::AlphaTestReference:
            value.value = static_cast<int>(settings.reference);
            needed = true;
            break;
        case RenderStateId::ZWrite:
            value.value = (!second_pass && settings.write_depth) ? 1 : 0;
            needed = true;
            break;
        default:
            break; // captured, never modified by this preset
        }
        if (!needed) {
            continue;
        }
        if (!sink_->write(states_[i], value)) {
            return false;
        }
    }
    return true;
}

std::size_t RenderStateScope::restore() noexcept {
    if (!active_ || sink_ == nullptr) {
        return 0;
    }
    std::size_t restored = 0;
    for (std::size_t i = 0; i < count_; ++i) {
        if (sink_->write(states_[i], saved_[i])) {
            ++restored;
        }
    }
    active_ = false;
    sink_ = nullptr;
    return restored;
}


} // namespace vcp

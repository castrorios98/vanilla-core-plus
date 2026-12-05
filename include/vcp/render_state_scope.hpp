#pragma once

#include <cstddef>
#include <cstdint>

namespace vcp {

// RENDER-002 — alpha-test state scope with exact RenderWare restoration.
//
// Research reference only (no code copied): aap/skygfx. Its documented dualPass
// option draws almost all transparent geometry twice so pixels above the alpha
// reference write colour and depth, and pixels below write colour only; the
// project has no detected licence, so nothing is reused. This module is an
// independent, backend-agnostic implementation of the state discipline that
// such a pass needs.
//
// The scope captures only an explicit allow-list of 3D states, applies the
// alpha-test presets for the two passes and restores the captured values
// exactly. HUD/radar/GPS states are on a hard deny-list: the scope cannot read,
// write or restore them, so it cannot disturb 2D drawing.

enum class RenderStateId : std::uint8_t {
    // Mutable 3D states.
    AlphaTestFunction = 0,
    AlphaTestReference,
    ZWrite,
    ZTestFunction,
    CullMode,
    TextureFilter,
    // Denied: owned by 2D/HUD drawing.
    BlendEnable,
    ScissorRect,
    Viewport,
    HudVertexAlpha,
    Count,
};

// True only for the six 3D states the scope may touch.
bool isMutableRenderState(RenderStateId state) noexcept;

// Values are abstract integers. Mapping them to RenderWare's own constants is
// the job of an accredited adapter; no numeric RW value is claimed here.
enum class AlphaTestFunction : int {
    Never = 0,
    Less = 1,
    Equal = 2,
    LessEqual = 3,
    Greater = 4,
    NotEqual = 5,
    GreaterEqual = 6,
    Always = 7,
};

struct RenderStateValue {
    int value{0};
};

class RenderStateSink {
public:
    virtual ~RenderStateSink() = default;
    virtual bool read(RenderStateId state, RenderStateValue& out) noexcept = 0;
    virtual bool write(RenderStateId state, RenderStateValue value) noexcept = 0;
};

struct AlphaTestSettings {
    // Pass A keeps pixels with alpha >= reference and writes depth; pass B keeps
    // alpha < reference and never writes depth. The two passes partition the
    // geometry exactly, so the boundary pixel is not drawn twice.
    std::uint8_t reference{128};
    bool write_depth{true};
};

class RenderStateScope {
public:
    static constexpr std::size_t kMaxStates = 8;

    ~RenderStateScope();

    RenderStateScope() = default;
    RenderStateScope(const RenderStateScope&) = delete;
    RenderStateScope& operator=(const RenderStateScope&) = delete;

    // Fails on an empty list, duplicates, denied states or more than kMaxStates.
    bool configure(const RenderStateId* states, std::size_t count) noexcept;

    // Captures every configured state, then applies the first-pass preset. If a
    // read fails nothing is written; if a write fails, already-applied writes
    // are rolled back and the scope stays inactive.
    bool begin(RenderStateSink& sink, const AlphaTestSettings& settings) noexcept;

    // Applies the second-pass preset (alpha below the reference, no depth
    // write). Requires an active scope; on failure the whole scope is restored.
    bool beginSecondPass(const AlphaTestSettings& settings) noexcept;

    // Restores every configured state and returns how many writes succeeded.
    std::size_t restore() noexcept;

    bool active() const noexcept { return active_; }
    bool configured() const noexcept { return configured_; }
    std::size_t stateCount() const noexcept { return count_; }
    RenderStateId stateAt(std::size_t index) const noexcept { return states_[index]; }

private:
    bool apply(bool second_pass, const AlphaTestSettings& settings) noexcept;

    RenderStateId states_[kMaxStates]{};
    RenderStateValue saved_[kMaxStates]{};
    RenderStateSink* sink_{nullptr};
    std::size_t count_{0};
    bool configured_{false};
    bool active_{false};
};

} // namespace vcp

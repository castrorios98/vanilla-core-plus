// RENDER-002 — alpha-test render state scope tests.
//
// Portable and deterministic: a mock RenderWare-like state sink. No game memory,
// no real RenderWare, no ASI. Checks stay active under NDEBUG.

#include "vcp/render_state_scope.hpp"

#include <cstdlib>
#include <iostream>

namespace {

int g_checks = 0;
int g_failures = 0;
int g_suite_failures = 0;

#define VCP_CK(expression)                                                     \
    do {                                                                       \
        ++g_checks;                                                            \
        if (!(expression)) {                                                   \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": "      \
                      << #expression << '\n';                                  \
            ++g_failures;                                                      \
            ++g_suite_failures;                                                \
        }                                                                      \
    } while (false)

bool harnessCountsFalseCondition() {
    int local_failures = 0;
#define LOCAL_CK(expression)                                                   \
    do {                                                                       \
        if (!(expression)) {                                                   \
            ++local_failures;                                                  \
        }                                                                      \
    } while (false)
    LOCAL_CK(false);
#undef LOCAL_CK
    return local_failures == 1;
}

constexpr int kStateCount = static_cast<int>(vcp::RenderStateId::Count);

int indexOf(vcp::RenderStateId state) {
    return static_cast<int>(state);
}

struct MockSink final : vcp::RenderStateSink {
    int values[kStateCount]{};
    int write_counts[kStateCount]{};
    int write_calls{0};
    int reads{0};
    int fail_read{-1};
    int fail_write_at{-1};

    bool read(vcp::RenderStateId state, vcp::RenderStateValue& out) noexcept override {
        const int index = indexOf(state);
        if (index == fail_read) {
            return false;
        }
        ++reads;
        out.value = values[index];
        return true;
    }

    bool write(vcp::RenderStateId state, vcp::RenderStateValue value) noexcept override {
        ++write_calls;
        if (write_calls == fail_write_at) {
            return false;
        }
        values[indexOf(state)] = value.value;
        ++write_counts[indexOf(state)];
        return true;
    }
};

void initialise(MockSink& sink) {
    sink.values[indexOf(vcp::RenderStateId::AlphaTestFunction)] = 0;
    sink.values[indexOf(vcp::RenderStateId::AlphaTestReference)] = 7;
    sink.values[indexOf(vcp::RenderStateId::ZWrite)] = 0;
    sink.values[indexOf(vcp::RenderStateId::ZTestFunction)] = 3;
    sink.values[indexOf(vcp::RenderStateId::CullMode)] = 2;
    sink.values[indexOf(vcp::RenderStateId::TextureFilter)] = 5;
    sink.values[indexOf(vcp::RenderStateId::BlendEnable)] = 1;
    sink.values[indexOf(vcp::RenderStateId::ScissorRect)] = 11;
    sink.values[indexOf(vcp::RenderStateId::Viewport)] = 22;
    sink.values[indexOf(vcp::RenderStateId::HudVertexAlpha)] = 33;
}

const vcp::RenderStateId kMutable[] = {
    vcp::RenderStateId::AlphaTestFunction,
    vcp::RenderStateId::AlphaTestReference,
    vcp::RenderStateId::ZWrite,
    vcp::RenderStateId::ZTestFunction,
    vcp::RenderStateId::CullMode,
    vcp::RenderStateId::TextureFilter,
};

void suiteS01Configuration() {
    vcp::RenderStateScope scope;

    VCP_CK(!scope.configure(nullptr, 0));
    VCP_CK(!scope.configure(kMutable, 0));
    VCP_CK(!scope.configure(kMutable, vcp::RenderStateScope::kMaxStates + 1));
    vcp::RenderStateScope prefix;
    VCP_CK(prefix.configure(kMutable, 3));
    VCP_CK(prefix.configure(kMutable, 6));
    VCP_CK(prefix.stateCount() == 6);

    // Duplicates are refused instead of being captured twice.
    const vcp::RenderStateId duplicate[] = {vcp::RenderStateId::ZWrite,
                                            vcp::RenderStateId::ZWrite};
    VCP_CK(!scope.configure(duplicate, 2));

    // HUD/2D states are on the deny-list for every entry point.
    const vcp::RenderStateId denied[] = {
        vcp::RenderStateId::BlendEnable,
        vcp::RenderStateId::ScissorRect,
        vcp::RenderStateId::Viewport,
        vcp::RenderStateId::HudVertexAlpha,
        vcp::RenderStateId::Count,
    };
    for (const auto state : denied) {
        VCP_CK(!vcp::isMutableRenderState(state));
        VCP_CK(!scope.configure(&state, 1));
    }
    for (const auto state : kMutable) {
        VCP_CK(vcp::isMutableRenderState(state));
    }
}

void suiteS02CaptureAndRestore() {
    MockSink sink;
    initialise(sink);

    vcp::RenderStateScope scope;
    VCP_CK(scope.configure(kMutable, 6));
    const vcp::AlphaTestSettings settings{};
    VCP_CK(scope.begin(sink, settings));
    VCP_CK(scope.active());

    // First pass: alpha >= reference, depth written.
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::AlphaTestFunction)] ==
           static_cast<int>(vcp::AlphaTestFunction::GreaterEqual));
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::AlphaTestReference)] == 128);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::ZWrite)] == 1);
    // States the preset does not own keep their captured values.
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::ZTestFunction)] == 3);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::CullMode)] == 2);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::TextureFilter)] == 5);

    // The caller may change anything during the pass; restore is still exact.
    sink.values[indexOf(vcp::RenderStateId::CullMode)] = 9;

    VCP_CK(scope.restore() == 6);
    VCP_CK(!scope.active());
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::AlphaTestFunction)] == 0);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::AlphaTestReference)] == 7);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::ZWrite)] == 0);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::ZTestFunction)] == 3);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::CullMode)] == 2);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::TextureFilter)] == 5);

    // Idempotent: nothing active, nothing written.
    const int writes = sink.write_calls;
    VCP_CK(scope.restore() == 0);
    VCP_CK(sink.write_calls == writes);
}

void suiteS03SecondPass() {
    MockSink sink;
    initialise(sink);

    vcp::RenderStateScope scope;
    VCP_CK(scope.configure(kMutable, 6));
    VCP_CK(scope.begin(sink, vcp::AlphaTestSettings{}));
    VCP_CK(scope.beginSecondPass(vcp::AlphaTestSettings{}));

    // Second pass: alpha < reference and no depth write.
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::AlphaTestFunction)] ==
           static_cast<int>(vcp::AlphaTestFunction::Less));
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::AlphaTestReference)] == 128);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::ZWrite)] == 0);

    VCP_CK(scope.restore() == 6);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::AlphaTestFunction)] == 0);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::ZWrite)] == 0);
}

void suiteS04ReadFailureChangesNothing() {
    MockSink sink;
    initialise(sink);
    sink.fail_read = indexOf(vcp::RenderStateId::ZWrite);

    vcp::RenderStateScope scope;
    VCP_CK(scope.configure(kMutable, 6));
    VCP_CK(!scope.begin(sink, vcp::AlphaTestSettings{}));
    VCP_CK(!scope.active());
    VCP_CK(sink.write_calls == 0);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::AlphaTestFunction)] == 0);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::ZWrite)] == 0);
}

void suiteS05WriteFailureRollsBack() {
    MockSink sink;
    initialise(sink);
    sink.fail_write_at = 2; // the second preset write fails

    vcp::RenderStateScope scope;
    VCP_CK(scope.configure(kMutable, 6));
    VCP_CK(!scope.begin(sink, vcp::AlphaTestSettings{}));
    VCP_CK(!scope.active());
    // Everything the failed preset touched was rolled back to the capture.
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::AlphaTestFunction)] == 0);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::AlphaTestReference)] == 7);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::ZWrite)] == 0);
}

void suiteS06HudStatesUntouched() {
    MockSink sink;
    initialise(sink);

    vcp::RenderStateScope scope;
    VCP_CK(scope.configure(kMutable, 6));
    VCP_CK(scope.begin(sink, vcp::AlphaTestSettings{}));
    VCP_CK(scope.beginSecondPass(vcp::AlphaTestSettings{}));
    VCP_CK(scope.restore() == 6);

    // 2D/HUD drawing owns these; the scope never reads, writes or restores them.
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::BlendEnable)] == 1);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::ScissorRect)] == 11);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::Viewport)] == 22);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::HudVertexAlpha)] == 33);
    VCP_CK(sink.write_counts[indexOf(vcp::RenderStateId::BlendEnable)] == 0);
    VCP_CK(sink.write_counts[indexOf(vcp::RenderStateId::ScissorRect)] == 0);
    VCP_CK(sink.write_counts[indexOf(vcp::RenderStateId::Viewport)] == 0);
    VCP_CK(sink.write_counts[indexOf(vcp::RenderStateId::HudVertexAlpha)] == 0);
}

void suiteS07Lifecycle() {
    MockSink sink;
    initialise(sink);
    {
        vcp::RenderStateScope scope;
        VCP_CK(scope.configure(kMutable, 6));
        VCP_CK(scope.restore() == 0); // before begin
        VCP_CK(scope.begin(sink, vcp::AlphaTestSettings{}));
        VCP_CK(!scope.begin(sink, vcp::AlphaTestSettings{})); // no double capture
        VCP_CK(sink.values[indexOf(vcp::RenderStateId::AlphaTestReference)] == 128);
    }
    // The destructor restored every captured state at the end of the block.
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::AlphaTestFunction)] == 0);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::AlphaTestReference)] == 7);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::ZWrite)] == 0);

    vcp::RenderStateScope unconfigured;
    VCP_CK(!unconfigured.begin(sink, vcp::AlphaTestSettings{}));
    VCP_CK(!unconfigured.beginSecondPass(vcp::AlphaTestSettings{}));
}

void suiteS08RepeatedCycles() {
    MockSink sink;
    initialise(sink);
    vcp::RenderStateScope scope;
    VCP_CK(scope.configure(kMutable, 6));

    for (int i = 0; i < 1000; ++i) {
        VCP_CK(scope.begin(sink, vcp::AlphaTestSettings{}));
        VCP_CK(scope.beginSecondPass(vcp::AlphaTestSettings{}));
        VCP_CK(scope.restore() == 6);
    }
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::AlphaTestFunction)] == 0);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::AlphaTestReference)] == 7);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::ZWrite)] == 0);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::CullMode)] == 2);
    VCP_CK(sink.values[indexOf(vcp::RenderStateId::Viewport)] == 22);
}

} // namespace

int main() {
    std::cout << "RENDER-002 - render state scope (C++17)\n";
#ifdef NDEBUG
    std::cout << "build: NDEBUG defined (Release-style)\n";
#else
    std::cout << "build: assertions enabled (Debug-style)\n";
#endif
    std::cout << '\n';

    VCP_CK(harnessCountsFalseCondition());

    std::cout << "configuration and HUD isolation\n";
    suiteS01Configuration();
    suiteS06HudStatesUntouched();

    std::cout << "capture, passes and restoration\n";
    suiteS02CaptureAndRestore();
    suiteS03SecondPass();
    suiteS07Lifecycle();

    std::cout << "failure handling and stability\n";
    suiteS04ReadFailureChangesNothing();
    suiteS05WriteFailureRollsBack();
    suiteS08RepeatedCycles();

    std::cout << '\n';
    if (g_failures != 0) {
        std::cerr << "RENDER-002: FAILED - " << g_failures << " of " << g_checks
                  << " checks failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "RENDER-002: ok - " << g_checks << " checks, 0 failed\n";
    return EXIT_SUCCESS;
}

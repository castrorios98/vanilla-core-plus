// LOD-003 — distant light system tests (stateful, portable, C++17).
//
// Portable and deterministic: no game memory, no RenderWare, no ASI. Checks stay
// active under NDEBUG; the harness proves it at startup. Build in Release for the
// performance/FPS suites.

#include "vcp/distant_lights.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>

std::size_t g_alloc_count = 0;

void* operator new(std::size_t size) {
    ++g_alloc_count;
    return std::malloc(size);
}
void operator delete(void* p) noexcept { std::free(p); }
void* operator new[](std::size_t size) {
    ++g_alloc_count;
    return std::malloc(size);
}
void operator delete[](void* p) noexcept { std::free(p); }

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

void closeTo(float actual, float expected, float tolerance, int line) {
    ++g_checks;
    if (!(std::abs(actual - expected) <= tolerance)) {
        std::cerr << "  FAIL " << __FILE__ << ':' << line << ": expected "
                  << expected << " within " << tolerance << ", got " << actual
                  << '\n';
        ++g_failures;
        ++g_suite_failures;
    }
}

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

vcp::DistantLightCamera cameraAtOrigin() {
    vcp::DistantLightCamera camera{};
    camera.fx = 0.0f;
    camera.fy = 0.0f;
    camera.fz = 1.0f;
    camera.rx = 1.0f;
    camera.ry = 0.0f;
    camera.rz = 0.0f;
    return camera;
}

vcp::DistantLight lightAt(std::uint32_t id, float x, float y, float z) {
    vcp::DistantLight light{};
    light.id = id;
    light.x = x;
    light.y = y;
    light.z = z;
    return light;
}

vcp::DistantLightConfig defaultConfig() {
    return vcp::DistantLightConfig{};
}

// ---------------------------------------------------------------------------
// L01 — configuration validation
// ---------------------------------------------------------------------------
void suiteL01Configuration() {
    vcp::DistantLightSystem system;
    const vcp::DistantLightCamera camera = cameraAtOrigin();
    const vcp::DistantLight light = lightAt(1, 0.0f, 0.0f, 100.0f);
    vcp::DistantLightOutput out[4]{};

    // Unconfigured system never emits anything.
    VCP_CK(system.update(camera, 0.0, &light, 1, out, 4) == 0);

    VCP_CK(system.configure(defaultConfig()));
    const auto good = system.config();

    // Rejected configurations leave the previous one intact.
    auto bad = good;
    bad.full_brightness_m = std::numeric_limits<float>::quiet_NaN();
    VCP_CK(!system.configure(bad));
    bad = good;
    bad.cull_m = std::numeric_limits<float>::infinity();
    VCP_CK(!system.configure(bad));
    bad = good;
    bad.full_brightness_m = 0.0f;
    VCP_CK(!system.configure(bad));
    bad = good;
    bad.cull_m = good.full_brightness_m;
    VCP_CK(!system.configure(bad));
    bad = good;
    bad.lod1_m = good.full_brightness_m;
    VCP_CK(!system.configure(bad));
    bad = good;
    bad.lod2_m = good.lod1_m;
    VCP_CK(!system.configure(bad));
    bad = good;
    bad.lod2_m = good.cull_m;
    VCP_CK(!system.configure(bad));
    bad = good;
    bad.horizontal_half_fov_deg = 4.0f;
    VCP_CK(!system.configure(bad));
    bad = good;
    bad.horizontal_half_fov_deg = 86.0f;
    VCP_CK(!system.configure(bad));
    bad = good;
    bad.reference_corona_px = 0.4f;
    VCP_CK(!system.configure(bad));
    bad = good;
    bad.min_corona_px = 0.0f;
    VCP_CK(!system.configure(bad));
    bad = good;
    bad.max_corona_px = good.reference_corona_px - 1.0f;
    VCP_CK(!system.configure(bad));
    bad = good;
    bad.max_corona_px = 300.0f;
    VCP_CK(!system.configure(bad));
    bad = good;
    bad.fade_out_seconds = 0.0;
    VCP_CK(!system.configure(bad));
    bad = good;
    bad.fade_out_seconds = std::numeric_limits<double>::infinity();
    VCP_CK(!system.configure(bad));
    bad = good;
    bad.max_lights = 0;
    VCP_CK(!system.configure(bad));
    bad = good;
    bad.max_lights = static_cast<std::uint16_t>(
        vcp::DistantLightSystem::kMaxLights + 1);
    VCP_CK(!system.configure(bad));

    VCP_CK(system.config().cull_m == good.cull_m);
    VCP_CK(system.update(camera, 0.0, &light, 1, out, 4) == 1);
}

// ---------------------------------------------------------------------------
// L02 — stable identity across frames
// ---------------------------------------------------------------------------
void suiteL02StableIdentity() {
    vcp::DistantLightSystem system;
    VCP_CK(system.configure(defaultConfig()));
    const vcp::DistantLightCamera camera = cameraAtOrigin();

    // Light 7 at 100 m, admitted in frame 0.
    const vcp::DistantLight a = lightAt(7, 0.0f, 0.0f, 100.0f);
    vcp::DistantLightOutput out[8]{};
    VCP_CK(system.update(camera, 0.0, &a, 1, out, 8) == 1);
    VCP_CK(out[0].id == 7);
    VCP_CK(out[0].index == 0);
    VCP_CK(out[0].lod == 0);
    closeTo(out[0].alpha, 1.0f, 1e-6f, __LINE__);
    VCP_CK(system.slotCount() == 1);

    // Same id in frame 1 keeps the slot (stable identity), no new admission.
    VCP_CK(system.update(camera, 0.01, &a, 1, out, 8) == 1);
    VCP_CK(out[0].id == 7);
    VCP_CK(system.slotCount() == 1);
    VCP_CK(system.admitted() == 1); // admitted once, not again

    // A different id at the same position is a distinct light.
    const vcp::DistantLight b = lightAt(8, 0.0f, 0.0f, 100.0f);
    VCP_CK(system.update(camera, 0.02, &b, 1, out, 8) == 2);
    VCP_CK(out[0].id == 7 || out[0].id == 8);
    VCP_CK(out[1].id == 7 || out[1].id == 8);
    VCP_CK(out[0].id != out[1].id);
    VCP_CK(system.slotCount() == 2);
}

// ---------------------------------------------------------------------------
// L03 — smoothstep distance fade
// ---------------------------------------------------------------------------
void suiteL03SmoothstepFade() {
    vcp::DistantLightSystem system;
    VCP_CK(system.configure(defaultConfig()));
    const vcp::DistantLightCamera camera = cameraAtOrigin();

    // Distances from full to cull: alpha must go 1 -> 0, monotonically.
    const float distances[] = {120.0f, 200.0f, 300.0f, 400.0f, 449.0f};
    vcp::DistantLight lights[5]{};
    for (int i = 0; i < 5; ++i) {
        lights[i] = lightAt(static_cast<std::uint32_t>(i + 1), 0.0f, 0.0f,
                            distances[i]);
    }
    vcp::DistantLightOutput out[8]{};
    const auto count = system.update(camera, 0.0, lights, 5, out, 8);
    VCP_CK(count == 5); // 449 m is inside the cull and still drawn

    closeTo(out[0].alpha, 1.0f, 1e-6f, __LINE__);   // at full: no fade
    VCP_CK(out[4].distance_m == 449.0f);

    float previous_alpha = 2.0f;
    for (std::size_t i = 0; i < count; ++i) {
        VCP_CK(out[i].alpha >= 0.0f);
        VCP_CK(out[i].alpha <= 1.0f);
        VCP_CK(out[i].alpha <= previous_alpha + 1e-6f); // monotonic decay
        previous_alpha = out[i].alpha;
    }

    // At the cull exactly (450 m): alpha reaches zero and the slot is freed,
    // so nothing is drawn. Use a fresh system so no other fading slots exist.
    vcp::DistantLightSystem sys3;
    VCP_CK(sys3.configure(defaultConfig()));
    const vcp::DistantLight at_cull = lightAt(99, 0.0f, 0.0f, 450.0f);
    vcp::DistantLightOutput cull_out[2]{};
    VCP_CK(sys3.update(camera, 0.0, &at_cull, 1, cull_out, 2) == 0);
    VCP_CK(sys3.slotCount() == 0);
    VCP_CK(sys3.faded_out() == 1);

    // Midpoint check on a fresh system: at 285 m, t = (285-120)/330 = 0.5,
    // smoothstep = 0.5, alpha = 0.5.
    vcp::DistantLightSystem sys2;
    VCP_CK(sys2.configure(defaultConfig()));
    const vcp::DistantLight mid = lightAt(99, 0.0f, 0.0f, 285.0f);
    vcp::DistantLightOutput mid_out[2]{};
    VCP_CK(sys2.update(camera, 0.0, &mid, 1, mid_out, 2) == 1);
    closeTo(mid_out[0].alpha, 0.5f, 1e-4f, __LINE__);
}

// ---------------------------------------------------------------------------
// L04 — deduplication within a frame
// ---------------------------------------------------------------------------
void suiteL04Deduplication() {
    vcp::DistantLightSystem system;
    VCP_CK(system.configure(defaultConfig()));
    const vcp::DistantLightCamera camera = cameraAtOrigin();

    // Same id (3) twice at different positions: first occurrence wins.
    vcp::DistantLight lights[4]{};
    lights[0] = lightAt(3, 0.0f, 0.0f, 100.0f);
    lights[1] = lightAt(3, 0.0f, 0.0f, 200.0f); // duplicate id
    lights[2] = lightAt(4, 0.0f, 0.0f, 300.0f);
    lights[3] = lightAt(4, 0.0f, 0.0f, 350.0f); // duplicate id
    vcp::DistantLightOutput out[8]{};
    const auto count = system.update(camera, 0.0, lights, 4, out, 8);
    VCP_CK(count == 2); // one per distinct id
    VCP_CK(system.duplicates() == 2);
    VCP_CK(out[0].id == 3);
    VCP_CK(out[0].index == 0); // first occurrence kept
    VCP_CK(out[1].id == 4);
    VCP_CK(out[1].index == 2); // first occurrence kept

    // Deterministic: repeat with identical input.
    vcp::DistantLightOutput out2[8]{};
    const auto count2 = system.update(camera, 0.01, lights, 4, out2, 8);
    VCP_CK(count2 == count);
    for (std::size_t i = 0; i < count; ++i) {
        VCP_CK(out[i].id == out2[i].id);
        VCP_CK(out[i].index == out2[i].index);
        VCP_CK(out[i].alpha == out2[i].alpha);
    }
}

// ---------------------------------------------------------------------------
// L05 — MAXC excess with permutations
// ---------------------------------------------------------------------------
void suiteL05MaxcExcess() {
    vcp::DistantLightConfig config = defaultConfig();
    config.max_lights = 5;
    vcp::DistantLightSystem system;
    VCP_CK(system.configure(config));
    const vcp::DistantLightCamera camera = cameraAtOrigin();

    // 12 distinct visible lights, budget 5: exactly 5 admitted deterministically
    // in input order, the rest deferred.
    constexpr int kCount = 12;
    vcp::DistantLight lights[kCount]{};
    for (int i = 0; i < kCount; ++i) {
        lights[i] = lightAt(static_cast<std::uint32_t>(i + 1), 0.0f, 0.0f,
                            150.0f + static_cast<float>(i) * 5.0f);
    }
    vcp::DistantLightOutput out[8]{};

    const auto count1 = system.update(camera, 0.0, lights, kCount, out, 8);
    VCP_CK(count1 == 5);
    VCP_CK(system.deferred() == 7);
    VCP_CK(system.slotCount() == 5);
    for (std::size_t i = 0; i < count1; ++i) {
        VCP_CK(out[i].id == static_cast<std::uint32_t>(i + 1));
        VCP_CK(out[i].index == static_cast<std::uint16_t>(i));
    }
    // No duplicates even under excess.
    for (std::size_t i = 0; i < count1; ++i) {
        for (std::size_t j = i + 1; j < count1; ++j) {
            VCP_CK(out[i].id != out[j].id);
        }
    }

    // Permutation: same set, shuffled order -> admitted set follows input order.
    vcp::DistantLight shuffled[kCount]{};
    for (int i = 0; i < kCount; ++i) {
        shuffled[i] = lights[(kCount - 1) - i]; // reverse
    }
    system.resetCounters();
    // Clear slots so the permutation test starts fresh: all ids are new again.
    // Advance time enough for existing slots to fade, then reconfigure is not
    // needed; instead simulate eligibility loss by not re-sending them.
    vcp::DistantLightOutput outb[8]{};
    // Advance time past fade-out so all slots are freed.
    for (double t = 0.0; t < 2.0; t += 0.01) {
        system.update(camera, t, nullptr, 0, outb, 8);
    }
    VCP_CK(system.slotCount() == 0);

    const auto count2 = system.update(camera, 2.0, shuffled, kCount, outb, 8);
    VCP_CK(count2 == 5);
    for (std::size_t i = 0; i < count2; ++i) {
        VCP_CK(outb[i].id ==
               static_cast<std::uint32_t>(kCount - static_cast<int>(i)));
    }
}

// ---------------------------------------------------------------------------
// L06 — NaN / invalid lights never drawn
// ---------------------------------------------------------------------------
void suiteL06Invalid() {
    vcp::DistantLightSystem system;
    VCP_CK(system.configure(defaultConfig()));
    const vcp::DistantLightCamera camera = cameraAtOrigin();
    vcp::DistantLightOutput out[8]{};

    const vcp::DistantLight nan_x = lightAt(1,
                                            std::numeric_limits<float>::quiet_NaN(),
                                            0.0f, 100.0f);
    VCP_CK(system.update(camera, 0.0, &nan_x, 1, out, 8) == 0);
    VCP_CK(system.culled_invalid() == 1);

    const vcp::DistantLight inf_z = lightAt(2, 0.0f, 0.0f,
                                            std::numeric_limits<float>::infinity());
    VCP_CK(system.update(camera, 0.0, &inf_z, 1, out, 8) == 0);
    VCP_CK(system.culled_invalid() == 2);

    // No NaN can leak into an output.
    const vcp::DistantLight good = lightAt(3, 0.0f, 0.0f, 100.0f);
    VCP_CK(system.update(camera, 0.0, &good, 1, out, 8) == 1);
    VCP_CK(std::isfinite(out[0].alpha));
    VCP_CK(std::isfinite(out[0].distance_m));
    VCP_CK(std::isfinite(out[0].size_px));
    VCP_CK(out[0].id == 3);
}

// ---------------------------------------------------------------------------
// L07 — saturation with fade: budget holds outgoing lights, deferred admission
// ---------------------------------------------------------------------------
void suiteL07SaturationWithFade() {
    vcp::DistantLightConfig config = defaultConfig();
    config.max_lights = 2;
    config.fade_out_seconds = 0.5;
    vcp::DistantLightSystem system;
    VCP_CK(system.configure(config));
    const vcp::DistantLightCamera camera = cameraAtOrigin();
    vcp::DistantLightOutput out[8]{};

    const vcp::DistantLight a = lightAt(1, 0.0f, 0.0f, 100.0f);
    const vcp::DistantLight b = lightAt(2, 0.0f, 0.0f, 200.0f);
    const vcp::DistantLight c = lightAt(3, 0.0f, 0.0f, 150.0f);

    // Frame 0: A and B admitted (budget=2 full).
    VCP_CK(system.update(camera, 0.0, &a, 1, out, 8) == 1);
    // B admitted; A is not resent so it begins fading out but is still drawn
    // at full alpha this frame (elapsed == 0). Output: A + B = 2.
    VCP_CK(system.update(camera, 0.0, &b, 1, out, 8) == 2);
    VCP_CK(system.slotCount() == 2);
    VCP_CK(system.admitted() == 2);

    // C is eligible but budget full -> deferred (outgoing B holds a slot).
    VCP_CK(system.update(camera, 0.0, &c, 1, out, 8) == 2);
    VCP_CK(system.deferred() == 1);
    VCP_CK(system.slotCount() == 2);

    // Frame 0.25: A present, B removed (starts fading), C still deferred.
    vcp::DistantLight ac[2]{a, c};
    VCP_CK(system.update(camera, 0.25, ac, 2, out, 8) == 2);
    VCP_CK(out[0].id == 1);
    // B is fading out but still occupies a slot -> C deferred again.
    // At elapsed 0.25/0.5, B's alpha = distanceAlpha(200) * 0.5 ≈ 0.4261.
    VCP_CK(system.deferred() == 2);
    bool found_b = false;
    for (std::size_t i = 0; i < 2; ++i) {
        if (out[i].id == 2) {
            found_b = true;
            closeTo(out[i].alpha, 0.4261f, 2e-3f, __LINE__);
        }
    }
    VCP_CK(found_b);

    // Frame 0.6: B's fade (0.6 >= 0.5) completes and its slot is freed.
    system.update(camera, 0.6, &a, 1, out, 8);
    VCP_CK(system.slotCount() == 1); // only A remains
    VCP_CK(system.faded_out() >= 1);

    // Frame 1.25: C can now be admitted (slot freed by B's fade-out).
    VCP_CK(system.update(camera, 1.25, &c, 1, out, 8) == 2);
    bool found_c = false;
    for (std::size_t i = 0; i < 2; ++i) {
        if (out[i].id == 3) {
            found_c = true;
        }
    }
    VCP_CK(found_c);
    VCP_CK(system.slotCount() == 2);
}

// ---------------------------------------------------------------------------
// L08 — loss of eligibility: light removed fades out then disappears
// ---------------------------------------------------------------------------
void suiteL08EligibilityLoss() {
    vcp::DistantLightConfig config = defaultConfig();
    config.fade_out_seconds = 0.25;
    vcp::DistantLightSystem system;
    VCP_CK(system.configure(config));
    const vcp::DistantLightCamera camera = cameraAtOrigin();
    vcp::DistantLightOutput out[8]{};

    const vcp::DistantLight a = lightAt(1, 0.0f, 0.0f, 100.0f);
    VCP_CK(system.update(camera, 0.0, &a, 1, out, 8) == 1);
    VCP_CK(out[0].alpha > 0.9f);

    // Remove A: it fades out over time instead of vanishing instantly.
    for (double t = 0.0; t < 0.2; t += 0.05) {
        VCP_CK(system.update(camera, t, nullptr, 0, out, 8) == 1);
        VCP_CK(out[0].id == 1);
        VCP_CK(out[0].alpha > 0.0f);
    }
    // Fade complete (0.25 s): slot freed, nothing drawn.
    VCP_CK(system.update(camera, 0.3, nullptr, 0, out, 8) == 0);
    VCP_CK(system.slotCount() == 0);
    VCP_CK(system.faded_out() == 1);
}

// ---------------------------------------------------------------------------
// L09 — 30 / 40 / 60 FPS performance
// ---------------------------------------------------------------------------
void suiteL09Fps() {
    vcp::DistantLightConfig config = defaultConfig();
    config.max_lights = 64;
    vcp::DistantLightSystem system;
    VCP_CK(system.configure(config));
    const vcp::DistantLightCamera camera = cameraAtOrigin();

    // 256 visible lights, budget 64: 64 admitted, 192 deferred each frame.
    constexpr int kCount = 256;
    static vcp::DistantLight lights[kCount]{};
    for (int i = 0; i < kCount; ++i) {
        lights[i] = lightAt(static_cast<std::uint32_t>(i + 1),
                            static_cast<float>((i % 31) - 15), 0.0f,
                            140.0f + static_cast<float>(i));
    }
    static vcp::DistantLightOutput out[64]{};

    const double frame_rates[] = {30.0, 40.0, 60.0};
    for (double fps : frame_rates) {
        const double frame_budget = 1.0 / fps;
        constexpr int kFrames = 4000;
        std::size_t total_written = 0;
        const auto start = std::chrono::high_resolution_clock::now();
        double now = 0.0;
        const double dt = 1.0 / fps;
        for (int f = 0; f < kFrames; ++f) {
            total_written +=
                system.update(camera, now, lights, kCount, out, 64);
            now += dt;
        }
        const auto stop = std::chrono::high_resolution_clock::now();
        const long long ns =
            std::chrono::duration_cast<std::chrono::nanoseconds>(stop - start)
                .count();
        const double ns_per_frame =
            static_cast<double>(ns) / static_cast<double>(kFrames);
        const double ns_per_light =
            static_cast<double>(ns) /
            (static_cast<double>(kFrames) * static_cast<double>(kCount));

        VCP_CK(total_written ==
               static_cast<std::size_t>(kFrames) * 64); // budget respected
        // Per-frame selection cost comfortably inside the frame budget.
        VCP_CK(ns_per_frame < frame_budget * 1e9 * 0.1);
        VCP_CK(ns_per_light < 1000.0); // no accidental allocations/sorting

        std::cout << "  L09 " << fps << " FPS: " << ns_per_light
                  << " ns/light, " << ns_per_frame / 1e6 << " ms/frame (budget "
                  << (frame_budget * 1e3) << " ms)\n";
    }
}

// ---------------------------------------------------------------------------
// L10 — worst-case hash (colliding ids stay correct and bounded)
// ---------------------------------------------------------------------------
void suiteL10WorstCaseHash() {
    vcp::DistantLightConfig config = defaultConfig();
    config.max_lights = 16;
    vcp::DistantLightSystem system;
    VCP_CK(system.configure(config));
    const vcp::DistantLightCamera camera = cameraAtOrigin();

    // Many ids that hash to the same bucket (id * golden ratio mod 512 equal).
    // 2654435761 * k mod 512: pick k so ids collide; use ids spaced by 512.
    constexpr int kCount = 32;
    vcp::DistantLight lights[kCount]{};
    for (int i = 0; i < kCount; ++i) {
        lights[i] = lightAt(static_cast<std::uint32_t>(1 + i * 512),
                            static_cast<float>(i % 17) * 3.0f, 0.0f,
                            150.0f + static_cast<float>(i));
    }
    vcp::DistantLightOutput out[32]{};

    // All 32 eligible, budget 16 -> 16 admitted deterministically, rest deferred.
    const auto count = system.update(camera, 0.0, lights, kCount, out, 32);
    VCP_CK(count == 16);
    VCP_CK(system.deferred() == 16);
    VCP_CK(system.slotCount() == 16);
    // No duplicate ids despite hash collisions.
    for (std::size_t i = 0; i < count; ++i) {
        for (std::size_t j = i + 1; j < count; ++j) {
            VCP_CK(out[i].id != out[j].id);
        }
    }
    VCP_CK(system.hash_probes() > 0);
    // Deterministic repeat.
    vcp::DistantLightOutput out2[32]{};
    const auto count2 = system.update(camera, 0.01, lights, kCount, out2, 32);
    VCP_CK(count2 == count);
    for (std::size_t i = 0; i < count; ++i) {
        VCP_CK(out[i].id == out2[i].id);
    }
}

// ---------------------------------------------------------------------------
// L11 — no per-frame allocation
// ---------------------------------------------------------------------------
void suiteL11NoPerFrameAllocation() {
    vcp::DistantLightSystem system;
    VCP_CK(system.configure(defaultConfig()));
    const vcp::DistantLightCamera camera = cameraAtOrigin();
    static vcp::DistantLight lights[64]{};
    for (int i = 0; i < 64; ++i) {
        lights[i] = lightAt(static_cast<std::uint32_t>(i + 1), 0.0f, 0.0f,
                            150.0f + static_cast<float>(i));
    }
    static vcp::DistantLightOutput out[64]{};

    g_alloc_count = 0;
    system.update(camera, 0.0, lights, 64, out, 64);
    const std::size_t first_frame = g_alloc_count;

    g_alloc_count = 0;
    system.update(camera, 0.016, lights, 64, out, 64);
    const std::size_t second_frame = g_alloc_count;

    VCP_CK(first_frame == 0);
    VCP_CK(second_frame == 0);
}

} // namespace

int main() {
    std::cout << "LOD-003 - distant light system (C++17)\n";
#ifdef NDEBUG
    std::cout << "build: NDEBUG defined (Release-style)\n";
#else
    std::cout << "build: assertions enabled (Debug-style)\n";
#endif
    std::cout << '\n';

    VCP_CK(harnessCountsFalseCondition());

    std::cout << "configuration and validity\n";
    suiteL01Configuration();
    suiteL06Invalid();

    std::cout << "identity, fade and deduplication\n";
    suiteL02StableIdentity();
    suiteL03SmoothstepFade();
    suiteL04Deduplication();

    std::cout << "budget, saturation and eligibility\n";
    suiteL05MaxcExcess();
    suiteL07SaturationWithFade();
    suiteL08EligibilityLoss();

    std::cout << "hash and memory guarantees\n";
    suiteL10WorstCaseHash();
    suiteL11NoPerFrameAllocation();

    std::cout << "frame-rate performance\n";
    suiteL09Fps();

    std::cout << '\n';
    if (g_failures != 0) {
        std::cerr << "LOD-003: FAILED - " << g_failures << " of " << g_checks
                  << " checks failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "LOD-003: ok - " << g_checks << " checks, 0 failed\n";
    return EXIT_SUCCESS;
}

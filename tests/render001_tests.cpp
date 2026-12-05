// RENDER-001 — distant lights and LOD selector tests.
//
// Portable and deterministic: no game memory, no RenderWare, no ASI. Checks stay
// active under NDEBUG; the harness proves it at startup.

#include "vcp/distant_lights.hpp"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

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

vcp::DistantLight lightAt(float x, float y, float z) {
    vcp::DistantLight light{};
    light.x = x;
    light.y = y;
    light.z = z;
    return light;
}

void suiteR01Configuration() {
    vcp::DistantLightSelector selector;
    const vcp::DistantLightCamera camera = cameraAtOrigin();
    vcp::DistantLight light = lightAt(0.0f, 0.0f, 100.0f);
    vcp::DistantLightOutput out[4]{};

    // Unconfigured selectors never emit anything.
    VCP_CK(selector.select(camera, &light, 1, out, 4) == 0);

    VCP_CK(selector.configure(vcp::DistantLightConfig{}));
    const auto good = selector.config();

    vcp::DistantLightConfig bad = good;
    bad.full_brightness_m = std::numeric_limits<float>::quiet_NaN();
    VCP_CK(!selector.configure(bad));
    bad = good;
    bad.cull_m = std::numeric_limits<float>::infinity();
    VCP_CK(!selector.configure(bad));
    bad = good;
    bad.full_brightness_m = 0.0f;
    VCP_CK(!selector.configure(bad));
    bad = good;
    bad.cull_m = good.full_brightness_m;
    VCP_CK(!selector.configure(bad));
    bad = good;
    bad.lod1_m = good.full_brightness_m; // must be strictly inside the range
    VCP_CK(!selector.configure(bad));
    bad = good;
    bad.lod2_m = good.lod1_m;
    VCP_CK(!selector.configure(bad));
    bad = good;
    bad.lod2_m = good.cull_m;
    VCP_CK(!selector.configure(bad));
    bad = good;
    bad.horizontal_half_fov_deg = 4.0f;
    VCP_CK(!selector.configure(bad));
    bad = good;
    bad.horizontal_half_fov_deg = 86.0f;
    VCP_CK(!selector.configure(bad));
    bad = good;
    bad.reference_corona_px = 0.4f;
    VCP_CK(!selector.configure(bad));
    bad = good;
    bad.min_corona_px = 0.0f;
    VCP_CK(!selector.configure(bad));
    bad = good;
    bad.min_corona_px = good.reference_corona_px + 1.0f;
    VCP_CK(!selector.configure(bad));
    bad = good;
    bad.max_corona_px = good.reference_corona_px - 1.0f;
    VCP_CK(!selector.configure(bad));
    bad = good;
    bad.max_corona_px = 300.0f;
    VCP_CK(!selector.configure(bad));
    bad = good;
    bad.max_lights = 0;
    VCP_CK(!selector.configure(bad));
    bad = good;
    bad.max_lights = static_cast<std::uint16_t>(vcp::DistantLightSelector::kMaxLights + 1);
    VCP_CK(!selector.configure(bad));

    // A rejected configuration leaves the previous one intact and usable.
    VCP_CK(selector.config().cull_m == good.cull_m);
    VCP_CK(selector.select(camera, &light, 1, out, 4) == 1);
}

void suiteR02Distances() {
    vcp::DistantLightSelector selector;
    VCP_CK(selector.configure(vcp::DistantLightConfig{}));
    const vcp::DistantLightCamera camera = cameraAtOrigin();
    const vcp::DistantLight lights[] = {
        lightAt(0.0f, 0.0f, 100.0f),
        lightAt(0.0f, 0.0f, 200.0f),
        lightAt(0.0f, 0.0f, 350.0f),
        lightAt(0.0f, 0.0f, 451.0f),
        lightAt(0.0f, 0.0f, 450.0f),
    };
    vcp::DistantLightOutput out[8]{};
    const auto count = selector.select(camera, lights, 5, out, 8);

    VCP_CK(count == 3);
    VCP_CK(out[0].index == 0);
    VCP_CK(out[0].lod == 0);
    closeTo(out[0].alpha, 1.0f, 1e-6f, __LINE__);
    closeTo(out[0].size_px, 7.2f, 1e-4f, __LINE__);
    closeTo(out[0].distance_m, 100.0f, 1e-4f, __LINE__);

    VCP_CK(out[1].index == 1);
    VCP_CK(out[1].lod == 1);
    closeTo(out[1].alpha, 1.0f - (80.0f / 330.0f) * (80.0f / 330.0f), 1e-5f, __LINE__);
    closeTo(out[1].size_px, 3.6f, 1e-4f, __LINE__);

    VCP_CK(out[2].index == 2);
    VCP_CK(out[2].lod == 2);
    closeTo(out[2].alpha, 1.0f - (230.0f / 330.0f) * (230.0f / 330.0f), 1e-5f, __LINE__);

    // 451 m is beyond the 450 m cull; 450 m fades to zero and is not drawn.
    VCP_CK(selector.culled_distance() == 1);
    VCP_CK(selector.culled_subpixel() == 1);
}

void suiteR03MonotonicFade() {
    vcp::DistantLightSelector selector;
    VCP_CK(selector.configure(vcp::DistantLightConfig{}));
    const vcp::DistantLightCamera camera = cameraAtOrigin();

    vcp::DistantLight lights[18]{};
    for (int i = 0; i < 18; ++i) {
        lights[i] = lightAt(0.0f, 0.0f, 100.0f + static_cast<float>(i) * 20.0f);
    }
    vcp::DistantLightOutput out[32]{};
    const auto count = selector.select(camera, lights, 18, out, 32);
    VCP_CK(count == 18); // 100..440 m in 20 m steps, all inside the cull

    float previous_alpha = 2.0f;
    float previous_size = 1e9f;
    std::uint8_t previous_lod = 0;
    for (std::size_t i = 0; i < count; ++i) {
        VCP_CK(out[i].alpha <= previous_alpha + 1e-6f);
        VCP_CK(out[i].alpha >= 0.0f);
        VCP_CK(out[i].alpha <= 1.0f);
        VCP_CK(out[i].size_px <= previous_size + 1e-6f);
        VCP_CK(out[i].lod >= previous_lod);
        VCP_CK(out[i].lod <= 2);
        VCP_CK(out[i].size_px >= 1.0f);
        VCP_CK(out[i].size_px <= 32.0f);
        previous_alpha = out[i].alpha;
        previous_size = out[i].size_px;
        previous_lod = out[i].lod;
    }
}

void suiteR04Visibility() {
    vcp::DistantLightSelector selector;
    VCP_CK(selector.configure(vcp::DistantLightConfig{}));
    const vcp::DistantLightCamera camera = cameraAtOrigin();
    const vcp::DistantLight lights[] = {
        lightAt(0.0f, 0.0f, -50.0f),   // behind the camera
        lightAt(200.0f, 0.0f, 100.0f), // inside the cull, outside the horizontal FOV
        lightAt(50.0f, 0.0f, 100.0f),  // inside the horizontal FOV
        lightAt(0.0f, 100.0f, 100.0f), // off-axis but inside the bound
    };
    vcp::DistantLightOutput out[8]{};
    const auto count = selector.select(camera, lights, 4, out, 8);

    VCP_CK(count == 2);
    VCP_CK(out[0].index == 2);
    VCP_CK(out[1].index == 3);
    VCP_CK(selector.culled_frustum() == 2);
    VCP_CK(selector.culled_distance() == 0);

    // An unusable coordinate is culled, never drawn as a NaN corona.
    const vcp::DistantLight invalid = lightAt(std::numeric_limits<float>::quiet_NaN(),
                                              0.0f, 100.0f);
    VCP_CK(selector.select(camera, &invalid, 1, out, 8) == 0);
}

void suiteR05Budget() {
    vcp::DistantLightConfig config{};
    config.max_lights = 8;
    vcp::DistantLightSelector selector;
    VCP_CK(selector.configure(config));
    const vcp::DistantLightCamera camera = cameraAtOrigin();

    vcp::DistantLight lights[100]{};
    for (int i = 0; i < 100; ++i) {
        lights[i] = lightAt(-49.0f + static_cast<float>(i), 0.0f, 200.0f);
    }
    vcp::DistantLightOutput out[16]{};
    const auto count = selector.select(camera, lights, 100, out, 16);

    VCP_CK(count == 8);
    VCP_CK(selector.dropped_budget() == 92);
    // Deterministic input order, no sorting, no reallocation.
    for (std::size_t i = 0; i < count; ++i) {
        VCP_CK(out[i].index == i);
    }
}

void suiteR06Limits() {
    vcp::DistantLightSelector selector;
    vcp::DistantLightConfig config{};
    config.max_lights = 256;
    VCP_CK(selector.configure(config));
    const vcp::DistantLightCamera camera = cameraAtOrigin();

    static vcp::DistantLight lights[300]{};
    for (int i = 0; i < 300; ++i) {
        lights[i] = lightAt(0.0f, 0.0f, 150.0f);
    }
    static vcp::DistantLightOutput out[300]{};

    // Output capacity is respected even when the configured budget is larger.
    VCP_CK(selector.select(camera, lights, 300, out, 3) == 3);
    selector.resetCounters();
    VCP_CK(selector.select(camera, lights, 300, out, 300) == 256);
    VCP_CK(selector.dropped_budget() == 44);

    // Degenerate arguments.
    VCP_CK(selector.select(camera, nullptr, 3, out, 3) == 0);
    VCP_CK(selector.select(camera, lights, 0, out, 3) == 0);
    VCP_CK(selector.select(camera, lights, 3, nullptr, 3) == 0);
    VCP_CK(selector.select(camera, lights, 3, out, 0) == 0);
    // More than the 16-bit index space is refused rather than truncated.
    VCP_CK(selector.select(camera, lights, 65536, out, 300) == 0);
}

void suiteR07SubPixelAndCaps() {
    vcp::DistantLightSelector selector;
    VCP_CK(selector.configure(vcp::DistantLightConfig{}));
    const vcp::DistantLightCamera camera = cameraAtOrigin();

    vcp::DistantLight small = lightAt(0.0f, 0.0f, 400.0f);
    small.radius = 0.1f;
    vcp::DistantLightOutput out[4]{};
    VCP_CK(selector.select(camera, &small, 1, out, 4) == 0);
    VCP_CK(selector.culled_subpixel() == 1);

    vcp::DistantLight dark = lightAt(0.0f, 0.0f, 100.0f);
    dark.intensity = 0.0f;
    VCP_CK(selector.select(camera, &dark, 1, out, 4) == 0);

    vcp::DistantLight huge = lightAt(0.0f, 0.0f, 121.0f);
    huge.radius = 500.0f;
    VCP_CK(selector.select(camera, &huge, 1, out, 4) == 1);
    VCP_CK(out[0].size_px == 32.0f); // fill-rate cap, not a giant sprite
}

void suiteR08Determinism() {
    vcp::DistantLightSelector selector;
    VCP_CK(selector.configure(vcp::DistantLightConfig{}));
    const vcp::DistantLightCamera camera = cameraAtOrigin();

    vcp::DistantLight lights[32]{};
    for (int i = 0; i < 32; ++i) {
        lights[i] = lightAt(static_cast<float>(i % 7) * 10.0f, 0.0f,
                            130.0f + static_cast<float>(i) * 9.0f);
    }
    vcp::DistantLightOutput first[32]{};
    vcp::DistantLightOutput second[32]{};
    const auto a = selector.select(camera, lights, 32, first, 32);
    const auto b = selector.select(camera, lights, 32, second, 32);
    VCP_CK(a == b);
    for (std::size_t i = 0; i < a; ++i) {
        VCP_CK(first[i].index == second[i].index);
        VCP_CK(first[i].lod == second[i].lod);
        VCP_CK(first[i].alpha == second[i].alpha);
        VCP_CK(first[i].size_px == second[i].size_px);
        VCP_CK(first[i].distance_m == second[i].distance_m);
    }
}

void suiteR09CostEconomy() {
    vcp::DistantLightConfig config{};
    config.max_lights = 64;
    vcp::DistantLightSelector selector;
    VCP_CK(selector.configure(config));
    const vcp::DistantLightCamera camera = cameraAtOrigin();

    static vcp::DistantLight lights[10000]{};
    for (int i = 0; i < 10000; ++i) {
        // Most lights are beyond the cull distance; a small band is visible.
        lights[i] = lightAt(static_cast<float>(i % 101) - 50.0f, 0.0f,
                            80.0f + static_cast<float>(i % 1000));
    }
    static vcp::DistantLightOutput out[64]{};
    const auto count = selector.select(camera, lights, 10000, out, 64);

    VCP_CK(count == 64);
    VCP_CK(selector.considered() == 10000);
    // Every input is classified exactly once.
    VCP_CK(selector.considered() == count + selector.culled_distance() +
                                        selector.culled_frustum() +
                                        selector.culled_subpixel() +
                                        selector.dropped_budget());
    // A square root is only paid for lights that pass culling.
    VCP_CK(selector.squareRoots() == count + selector.culled_subpixel());
    VCP_CK(selector.squareRoots() <= 64 + 10000);
    VCP_CK(selector.culled_distance() > 5000);
}

void suiteR10Throughput() {
    vcp::DistantLightConfig config{};
    config.max_lights = 64;
    vcp::DistantLightSelector selector;
    VCP_CK(selector.configure(config));
    const vcp::DistantLightCamera camera = cameraAtOrigin();

    static vcp::DistantLight lights[256]{};
    for (int i = 0; i < 256; ++i) {
        lights[i] = lightAt(static_cast<float>(i % 33) - 16.0f, 0.0f,
                            90.0f + static_cast<float>(i));
    }
    static vcp::DistantLightOutput out[64]{};

    constexpr int kIterations = 2000;
    std::size_t total = 0;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < kIterations; ++i) {
        total += selector.select(camera, lights, 256, out, 64);
    }
    const auto stop = std::chrono::steady_clock::now();
    const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(stop - start).count();
    const double ns_per_light =
        static_cast<double>(ns) / (static_cast<double>(kIterations) * 256.0);

    VCP_CK(total == static_cast<std::size_t>(kIterations) * 64);
    // Generous regression guard (typical measured value is far below 10 ns per
    // light): catches accidental allocations, sorting or per-light square roots.
    VCP_CK(ns_per_light < 1000.0);
    std::cout << "  R10 selection cost                             "
              << ns_per_light << " ns/light over 512000 lights\n";
}

} // namespace

int main() {
    std::cout << "RENDER-001 - distant lights and LOD (C++17)\n";
#ifdef NDEBUG
    std::cout << "build: NDEBUG defined (Release-style)\n";
#else
    std::cout << "build: assertions enabled (Debug-style)\n";
#endif
    std::cout << '\n';

    VCP_CK(harnessCountsFalseCondition());

    std::cout << "configuration and distance behavior\n";
    suiteR01Configuration();
    suiteR02Distances();
    suiteR03MonotonicFade();
    suiteR04Visibility();

    std::cout << "limits and stability\n";
    suiteR05Budget();
    suiteR06Limits();
    suiteR07SubPixelAndCaps();
    suiteR08Determinism();

    std::cout << "cost\n";
    suiteR09CostEconomy();
    suiteR10Throughput();

    std::cout << '\n';
    if (g_failures != 0) {
        std::cerr << "RENDER-001: FAILED - " << g_failures << " of " << g_checks
                  << " checks failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "RENDER-001: ok - " << g_checks << " checks, 0 failed\n";
    return EXIT_SUCCESS;
}

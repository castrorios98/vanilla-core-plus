// CORE-042 — distant light pool: fade clock, pool identity, deterministic selection.
// Portable and deterministic: no game memory, no RenderWare, no ASI. Checks stay
// active under NDEBUG, and this file never modifies the RENDER-001 suite.

#include "vcp/distant_lights_pool.hpp"

#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {

int g_checks = 0;
int g_failures = 0;

#define VCP_CK(expression)                                                  \
    do {                                                                    \
        ++g_checks;                                                         \
        if (!(expression)) {                                                \
            std::cerr << "  FAIL " << __FILE__ << ':' << __LINE__ << ": "   \
                      << #expression << '\n';                               \
            ++g_failures;                                                   \
        }                                                                   \
    } while (false)

using namespace vcp;

DistantLightCamera cameraAt(float z) {
    DistantLightCamera camera{};
    camera.px = 0.0f;
    camera.py = 0.0f;
    camera.pz = z;
    camera.fx = 0.0f;
    camera.fy = 0.0f;
    camera.fz = 1.0f;
    camera.rx = 1.0f;
    camera.ry = 0.0f;
    camera.rz = 0.0f;
    return camera;
}

DistantLight lightAt(float z, float intensity = 1.0f) {
    DistantLight light{};
    light.x = 0.0f;
    light.y = 0.0f;
    light.z = z;
    light.radius = 1.5f;
    light.intensity = intensity;
    return light;
}

PoolConfig baseConfig(std::size_t capacity = 8) {
    PoolConfig config{};
    config.capacity = capacity;
    config.fade.max_dt_s = 0.25;
    config.fade.fade_in_s = 0.20;
    config.fade.fade_out_s = 0.35;
    config.policy = FadePolicy::Clamp;
    return config;
}

// Runs one frame at `fps` until the pool settles, with the lights already fitted.
template <typename Lights>
void settle(DistantLightPool& pool, const DistantLightCamera& camera, const Lights& lights,
            unsigned frames = 60) {
    for (unsigned i = 0; i < frames; ++i) {
        pool.update(1.0 / 60.0, camera, lights.data(), lights.size());
    }
}

void fadeChecks() {
    const FadeParams params{0.25, 0.20, 0.35};
    double opacity = 0.5;
    VCP_CK(valid_fade_params(params));
    VCP_CK(!valid_fade_params(FadeParams{0.0, 0.2, 0.3}));
    VCP_CK(!valid_fade_params(FadeParams{NAN, 0.2, 0.3}));
    VCP_CK(!valid_fade_params(FadeParams{0.25, 0.0, 0.3}));
    VCP_CK(!valid_fade_params(FadeParams{0.25, -1.0, 0.3}));

    // Unusable steps never move opacity and never jump to the target.
    VCP_CK(!advance_fade(opacity, 1.0, NAN, params, FadePolicy::Clamp) && opacity == 0.5);
    VCP_CK(!advance_fade(opacity, 1.0, INFINITY, params, FadePolicy::Clamp) && opacity == 0.5);
    VCP_CK(!advance_fade(opacity, 1.0, 0.0, params, FadePolicy::Clamp) && opacity == 0.5);
    VCP_CK(!advance_fade(opacity, 1.0, -0.02, params, FadePolicy::Clamp) && opacity == 0.5);
    VCP_CK(!advance_fade(opacity, 0.5, 0.02, params, FadePolicy::Clamp) && opacity == 0.5);
    VCP_CK(!advance_fade(opacity, 1.0, 0.02, params, static_cast<FadePolicy>(7)) &&
           opacity == 0.5);

    // Long step: Clamp shortens it, Discard refuses it.
    VCP_CK(advance_fade(opacity, 1.0, 5.0, params, FadePolicy::Clamp));
    // Clamped step: 0.25 s of a 0.20 s fade saturates at 1.
    VCP_CK(opacity == 1.0);
    double refused = 0.5;
    VCP_CK(!advance_fade(refused, 1.0, 5.0, params, FadePolicy::Discard) && refused == 0.5);

    // Full transitions take exactly the configured time.
    double rise = 0.0;
    VCP_CK(advance_fade(rise, 1.0, 0.20, params, FadePolicy::Clamp) && rise == 1.0);
    // max_dt_s = 0.25, so the 0.35 s fade needs more than one step.
    double down = 1.0;
    for (int i = 0; i < 4; ++i) advance_fade(down, 0.0, 0.10, params, FadePolicy::Clamp);
    VCP_CK(down == 0.0);
    VCP_CK(rise == 1.0);

    // Frame-rate independence: 1 s of simulation at 30, 40 and 60 FPS agrees.
    double at30 = 0.0, at40 = 0.0, at60 = 0.0;
    for (int i = 0; i < 30; ++i) advance_fade(at30, 1.0, 1.0 / 30.0, params, FadePolicy::Clamp);
    for (int i = 0; i < 40; ++i) advance_fade(at40, 1.0, 1.0 / 40.0, params, FadePolicy::Clamp);
    for (int i = 0; i < 60; ++i) advance_fade(at60, 1.0, 1.0 / 60.0, params, FadePolicy::Clamp);
    VCP_CK(at30 == 1.0 && at40 == 1.0 && at60 == 1.0);

    double partial30 = 0.0, partial60 = 0.0;
    for (int i = 0; i < 3; ++i) advance_fade(partial30, 1.0, 1.0 / 30.0, params, FadePolicy::Clamp);
    for (int i = 0; i < 6; ++i) advance_fade(partial60, 1.0, 1.0 / 60.0, params, FadePolicy::Clamp);
    VCP_CK(std::abs(partial30 - partial60) < 1e-12 && partial30 > 0.0 && partial30 < 1.0);

    // Reversal moves back down, it does not snap.
    double reversal = 0.9;
    VCP_CK(advance_fade(reversal, 0.0, 1.0 / 60.0, params, FadePolicy::Clamp));
    VCP_CK(reversal < 0.9 && reversal > 0.0);

    // Caller opacity is sanitized; the function is not iteratively idempotent.
    double wild = 7.0;
    VCP_CK(advance_fade(wild, 1.0, 1.0 / 60.0, params, FadePolicy::Clamp) && wild == 1.0);
    double not_nan = NAN;
    VCP_CK(advance_fade(not_nan, 1.0, 0.10, params, FadePolicy::Clamp));
    VCP_CK(std::isfinite(not_nan) && not_nan > 0.0 && not_nan < 1.0);
    double step1 = 0.0;
    advance_fade(step1, 1.0, 0.05, params, FadePolicy::Clamp);
    const double first = step1;
    advance_fade(step1, 1.0, 0.05, params, FadePolicy::Clamp);
    VCP_CK(step1 > first);
}

void configChecks() {
    DistantLightPool pool;
    VCP_CK(pool.configure(PoolConfig{}));  // defaults are valid: capacity 64
    PoolConfig zero = baseConfig();
    zero.capacity = 0;
    VCP_CK(!pool.configure(zero));
    PoolConfig big = baseConfig();
    big.capacity = DistantLightPool::kMaxPool + 1;
    VCP_CK(!pool.configure(big));
    VCP_CK(pool.configure(baseConfig(1)));
    VCP_CK(pool.capacity() == 1);
    VCP_CK(pool.configure(baseConfig(DistantLightPool::kMaxPool)));
    VCP_CK(pool.capacity() == DistantLightPool::kMaxPool);

    PoolConfig bad_margin = baseConfig();
    bad_margin.resident_margin = 0.5;
    VCP_CK(!pool.configure(bad_margin));
    PoolConfig bad_bonus = baseConfig();
    bad_bonus.replace_bonus = 2.0;
    VCP_CK(!pool.configure(bad_bonus));
    PoolConfig bad_fade = baseConfig();
    bad_fade.fade.max_dt_s = 0.0;
    VCP_CK(!pool.configure(bad_fade));
    PoolConfig bad_selector = baseConfig();
    bad_selector.selection.cull_m = 100.0f;  // <= full brightness
    VCP_CK(!pool.configure(bad_selector));
    VCP_CK(pool.configure(baseConfig(8)));
    // A rejected configuration did not disturb the accepted one.
    VCP_CK(pool.capacity() == 8 && pool.configured());
}

void lifecycleChecks() {
    DistantLightPool pool;
    VCP_CK(pool.configure(baseConfig(4)));
    const DistantLightCamera camera = cameraAt(0.0f);
    const IdentifiedLight lights[2] = {{10, lightAt(100.0f)}, {11, lightAt(140.0f)}};

    VCP_CK(pool.update(1.0 / 60.0, camera, lights, 2));
    VCP_CK(pool.activeCount() == 2 && pool.usedCount() == 2);
    VCP_CK(pool.update(-0.01, camera, lights, 2) == false);
    VCP_CK(pool.update(NAN, camera, lights, 2) == false);
    VCP_CK(pool.update(1.0 / 60.0, camera, nullptr, 2) == false);
    DistantLightCamera bad = camera;
    bad.px = INFINITY;
    VCP_CK(pool.update(1.0 / 60.0, bad, lights, 2) == false);

    // Opacity starts at zero and advances by simulation time, not by one frame.
    SlotView view{};
    LightHandle first{0, 0};
    for (std::uint32_t i = 0; i < 4; ++i) {
        if (pool.resolve(LightHandle{i, 1}, view)) {
            first = LightHandle{i, 1};
            break;
        }
    }
    VCP_CK(first.generation == 1);
    VCP_CK(pool.resolve(first, view));
    VCP_CK(view.opacity >= 0.0 && view.opacity < 1.0);
    const double before = view.opacity;
    VCP_CK(pool.update(0.05, camera, lights, 2));
    pool.resolve(first, view);
    VCP_CK(view.opacity > before);

    // Pause: geometry updates, opacity and slots do not move.
    const double paused = view.opacity;
    VCP_CK(pool.update(0.0, camera, lights, 2));
    pool.resolve(first, view);
    VCP_CK(view.opacity == paused && pool.usedCount() == 2);

    // Invalid handles are rejected before any narrowing use.
    VCP_CK(!pool.resolve(LightHandle{0xFFFFFFFFu, 1}, view));
    VCP_CK(!pool.resolve(LightHandle{99, 1}, view));
    VCP_CK(!pool.resolve(LightHandle{0, 0}, view));
    VCP_CK(!pool.resolve(LightHandle{0, 7}, view));
    VCP_CK(pool.rejectedHandles() >= 4);

    // Settle, then retire: the slot drains and only then frees.
    settle(pool, camera, std::array<IdentifiedLight, 2>{lights[0], lights[1]});
    VCP_CK(pool.resolve(first, view) && view.state == SlotState::Active && view.opacity == 1.0);
    VCP_CK(pool.retire(first));
    VCP_CK(pool.retire(first));  // idempotent
    VCP_CK(pool.resolve(first, view) && view.state == SlotState::Retired);
    // Still visible in the input, but a retired light must not come back.
    VCP_CK(pool.update(1.0 / 60.0, camera, lights, 2));
    VCP_CK(pool.resolve(first, view) && view.state == SlotState::Retired);
    for (int i = 0; i < 30; ++i) pool.update(1.0 / 60.0, camera, lights, 2);
    VCP_CK(!pool.resolve(first, view));  // freed, generation bumped
    VCP_CK(pool.rejectedHandles() >= 5);

    // Reuse: the freed slot takes a new identity with a new generation.
    const IdentifiedLight late[1] = {{99, lightAt(120.0f)}};
    VCP_CK(pool.update(1.0 / 60.0, camera, late, 1));
    bool found = false;
    for (std::uint32_t i = 0; i < 4; ++i) {
        if (pool.resolve(LightHandle{i, 2}, view) && view.id == 99) {
            found = true;
            VCP_CK(view.size_px > 0.0f && view.distance_m > 0.0f);
        }
    }
    VCP_CK(found);

    // reset() bumps the pool identity and invalidates every handle.
    const std::uint32_t identity = pool.poolIdentity();
    pool.reset();
    VCP_CK(pool.poolIdentity() != identity);
    VCP_CK(pool.usedCount() == 0);
    VCP_CK(!pool.resolve(first, view));
}

void selectionChecks() {
    DistantLightPool pool;
    VCP_CK(pool.configure(baseConfig(6)));
    const DistantLightCamera camera = cameraAt(0.0f);

    // 24 candidates, all visible; only 6 fit.
    IdentifiedLight many[24]{};
    for (int i = 0; i < 24; ++i) {
        many[i].id = static_cast<std::uint32_t>(100 + i);
        many[i].light = lightAt(130.0f + static_cast<float>(i) * 8.0f);
    }
    VCP_CK(pool.update(1.0 / 60.0, camera, many, 24));
    VCP_CK(pool.usedCount() == 6);
    VCP_CK(pool.deferred() > 0);
    VCP_CK(pool.examined() == 24);

    // Deterministic and permutation invariant: same chosen set for several orders.
    auto chosenIds = [](IdentifiedLight* list, std::size_t count,
                        std::uint32_t* out) {
        DistantLightPool fresh;
        fresh.configure(baseConfig(6));
        fresh.update(1.0 / 60.0, cameraAt(0.0f), list, count);
        std::size_t written = 0;
        SlotView view{};
        for (std::uint32_t i = 0; i < 6; ++i) {
            if (fresh.resolve(LightHandle{i, 1}, view)) out[written++] = view.id;
        }
        return written;
    };
    std::uint32_t baseline[6]{};
    const std::size_t baselineCount = chosenIds(many, 24, baseline);
    VCP_CK(baselineCount == 6);
    std::uint32_t order[24]{};
    for (int i = 0; i < 24; ++i) order[i] = static_cast<std::uint32_t>(i);
    std::uint32_t seed = 12345u;
    bool same = true;
    for (int round = 0; round < 12; ++round) {
        for (int i = 23; i > 0; --i) {
            seed = seed * 1664525u + 1013904223u;
            const int j = static_cast<int>(seed % static_cast<std::uint32_t>(i + 1));
            const std::uint32_t swap = order[i];
            order[i] = order[j];
            order[j] = swap;
        }
        IdentifiedLight shuffled[24]{};
        for (int i = 0; i < 24; ++i) shuffled[i] = many[order[i]];
        std::uint32_t result[6]{};
        const std::size_t count = chosenIds(shuffled, 24, result);
        if (count != baselineCount) same = false;
        for (std::size_t i = 0; i < count && same; ++i) {
            bool present = false;
            for (std::size_t j = 0; j < baselineCount; ++j) present = present || result[i] == baseline[j];
            same = same && present;
        }
    }
    VCP_CK(same);

    // Duplicates by identity collapse to one slot; the better score wins.
    DistantLightPool dedup;
    dedup.configure(baseConfig(4));
    IdentifiedLight twins[2] = {{55, lightAt(300.0f)}, {55, lightAt(150.0f)}};
    VCP_CK(dedup.update(1.0 / 60.0, camera, twins, 2));
    VCP_CK(dedup.usedCount() == 1);
    SlotView view{};
    VCP_CK(dedup.resolve(LightHandle{0, 1}, view) && view.id == 55);
    VCP_CK(std::abs(view.distance_m - 150.0f) < 0.5f);

    // NaN and zero identity never enter the pool.
    DistantLightPool invalid;
    invalid.configure(baseConfig(4));
    IdentifiedLight broken[2] = {{0, lightAt(100.0f)}, {77, lightAt(100.0f)}};
    broken[1].light.x = NAN;
    VCP_CK(invalid.update(1.0 / 60.0, camera, broken, 2));
    VCP_CK(invalid.usedCount() == 0);

    // Hysteresis: a resident just beyond cull survives; a challenger must be
    // strictly better to displace it.
    DistantLightPool hysteresis;
    PoolConfig config = baseConfig(2);
    config.resident_margin = 1.20;
    config.replace_bonus = 0.05;
    VCP_CK(hysteresis.configure(config));
    IdentifiedLight resident[1] = {{1, lightAt(400.0f)}};
    VCP_CK(hysteresis.update(1.0 / 60.0, camera, resident, 1));
    VCP_CK(hysteresis.usedCount() == 1);
    // 470 m: beyond cull (450) but inside 450 * 1.2 = 540.
    IdentifiedLight drift[1] = {{1, lightAt(470.0f)}};
    VCP_CK(hysteresis.update(1.0 / 60.0, camera, drift, 1));
    VCP_CK(hysteresis.usedCount() == 1);
    VCP_CK(hysteresis.activeCount() == 1);
    // 600 m: outside the margin, so it leaves.
    IdentifiedLight gone[1] = {{1, lightAt(600.0f)}};
    VCP_CK(hysteresis.update(1.0 / 60.0, camera, gone, 1));
    VCP_CK(hysteresis.usedCount() == 1 && hysteresis.activeCount() == 0);

    // Deferred admission is revalidated: a candidate that disappears is not kept.
    DistantLightPool deferred;
    deferred.configure(baseConfig(1));
    IdentifiedLight crowded[3] = {{201, lightAt(100.0f)},
                                  {202, lightAt(120.0f)},
                                  {203, lightAt(140.0f)}};
    VCP_CK(deferred.update(1.0 / 60.0, camera, crowded, 3));
    VCP_CK(deferred.usedCount() == 1);
    VCP_CK(deferred.deferred() > 0);
    IdentifiedLight onlyFirst[1] = {crowded[0]};
    VCP_CK(deferred.update(1.0 / 60.0, camera, onlyFirst, 1));
    VCP_CK(deferred.usedCount() == 1);

    // Work bound: one evaluation per examined light, no unbounded growth.
    VCP_CK(pool.slotProbes() < 200000 && pool.examined() >= 24);
}

void parityChecks() {
    // The pool's scoring mirrors RENDER-001. Compare against the real selector.
    DistantLightPool pool;
    VCP_CK(pool.configure(baseConfig(2)));
    DistantLightSelector reference;
    VCP_CK(reference.configure(baseConfig(2).selection));
    const DistantLightCamera camera = cameraAt(0.0f);
    const float distances[5] = {100.0f, 200.0f, 300.0f, 400.0f, 440.0f};
    for (float distance : distances) {
        IdentifiedLight light[1] = {{500, lightAt(distance)}};
        DistantLightSelector fresh;
        fresh.configure(baseConfig(2).selection);
        DistantLightOutput expected[1]{};
        const std::size_t count = fresh.select(camera, &light[0].light, 1, expected, 1);
        VCP_CK(count == 1);
        DistantLightPool single;
        single.configure(baseConfig(2));
        VCP_CK(single.update(1.0 / 60.0, camera, light, 1));
        SlotView view{};
        VCP_CK(single.resolve(LightHandle{0, 1}, view));
        VCP_CK(view.lod == expected[0].lod);
        VCP_CK(std::abs(view.size_px - expected[0].size_px) < 1e-3f);
        VCP_CK(std::abs(view.distance_m - expected[0].distance_m) < 1e-3f);
        VCP_CK(std::abs(view.score - static_cast<double>(expected[0].alpha) *
                                        (1.0 - expected[0].distance_m /
                                                   baseConfig(2).selection.cull_m)) < 1e-5);
    }
}

} // namespace

int main() {
    fadeChecks();
    configChecks();
    lifecycleChecks();
    selectionChecks();
    parityChecks();

    if (g_failures != 0) {
        std::cerr << "CORE-042: " << g_failures << " failed of " << g_checks << " checks\n";
        return EXIT_FAILURE;
    }
    std::cout << "CORE-042: ok - " << g_checks << " checks, 0 failed\n";
    std::cout << "sizeof(DistantLightPool)=" << sizeof(DistantLightPool)
              << " sizeof(DistantLightSelector)=" << sizeof(DistantLightSelector) << '\n';
    return EXIT_SUCCESS;
}

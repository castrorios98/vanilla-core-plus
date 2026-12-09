// CORE-042 — A/B with equal load: stateless RENDER-001 selector vs the pool.
// Host CPU only. Not frame time in the game and not an FPS claim.
#include "vcp/distant_lights_pool.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

using namespace vcp;

constexpr std::size_t kMaxLights = 4096;

struct Samples {
    std::array<double, kMaxLights> values{};
    std::size_t count{0};
    void add(double value) {
        if (count < values.size()) values[count++] = value;
    }
    double percentile(double fraction) const {
        std::array<double, kMaxLights> copy = values;
        std::sort(copy.begin(), copy.begin() + static_cast<std::ptrdiff_t>(count));
        auto rank = static_cast<std::size_t>(fraction * static_cast<double>(count));
        if (rank >= count) rank = count - 1;
        return copy[rank];
    }
    double mean() const {
        double total = 0.0;
        for (std::size_t i = 0; i < count; ++i) total += values[i];
        return count ? total / static_cast<double>(count) : 0.0;
    }
    double worst() const {
        double top = 0.0;
        for (std::size_t i = 0; i < count; ++i) top = std::max(top, values[i]);
        return top;
    }
};

DistantLight lightAt(std::size_t index, float base_distance) {
    DistantLight light{};
    const float angle = static_cast<float>(index) * 0.37f;
    light.x = std::cos(angle) * 40.0f;
    light.y = 2.5f;
    light.z = base_distance + static_cast<float>(index % 200) * 1.5f;
    light.radius = 1.5f;
    light.intensity = 1.0f;
    return light;
}

} // namespace

int main(int argc, char** argv) {
    int fps = 60;
    std::size_t lights = 2000;
    std::size_t frames = 300;
    std::size_t capacity = 64;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--fps") == 0 && i + 1 < argc) fps = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--lights") == 0 && i + 1 < argc)
            lights = static_cast<std::size_t>(std::strtoul(argv[++i], nullptr, 10));
        else if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc)
            frames = static_cast<std::size_t>(std::strtoul(argv[++i], nullptr, 10));
        else if (std::strcmp(argv[i], "--capacity") == 0 && i + 1 < argc)
            capacity = static_cast<std::size_t>(std::strtoul(argv[++i], nullptr, 10));
    }
    if ((fps != 30 && fps != 40 && fps != 60) || lights == 0 || lights > kMaxLights ||
        frames == 0 || frames > kMaxLights || capacity == 0 ||
        capacity > DistantLightPool::kMaxPool) {
        std::printf("usage: --fps 30|40|60 --lights 1..4096 --frames 1..4096 --capacity 1..256\n");
        return 2;
    }
    const double dt = 1.0 / static_cast<double>(fps);

    static DistantLight geometry[kMaxLights];
    static IdentifiedLight identified[kMaxLights];
    static DistantLightOutput outputs[256];
    for (std::size_t i = 0; i < lights; ++i) {
        geometry[i] = lightAt(i, 120.0f);
        identified[i].id = static_cast<std::uint32_t>(i + 1);
        identified[i].light = geometry[i];
    }

    DistantLightCamera camera{};
    camera.pz = 0.0f;
    camera.fz = 1.0f;
    camera.rx = 1.0f;

    PoolConfig config{};
    config.capacity = capacity;
    config.selection.max_lights = static_cast<std::uint16_t>(capacity);
    DistantLightPool pool;
    if (!pool.configure(config)) {
        std::printf("pool configure failed\n");
        return 3;
    }
    DistantLightSelector selector;
    if (!selector.configure(config.selection)) {
        std::printf("selector configure failed\n");
        return 4;
    }

    Samples baseline{};
    std::size_t written = 0;
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const auto start = std::chrono::steady_clock::now();
        written += selector.select(camera, geometry, lights, outputs,
                                   sizeof(outputs) / sizeof(outputs[0]));
        const auto end = std::chrono::steady_clock::now();
        baseline.add(std::chrono::duration<double, std::micro>(end - start).count());
        // Move the camera so both variants see changing distances.
        camera.pz += 0.75f;
    }

    Samples pooled{};
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const auto start = std::chrono::steady_clock::now();
        const bool ok = pool.update(dt, camera, identified, lights);
        const auto end = std::chrono::steady_clock::now();
        if (!ok) return 5;
        pooled.add(std::chrono::duration<double, std::micro>(end - start).count());
        camera.pz -= 0.75f;
    }

    std::printf("fps=%d\nlights=%zu\nframes=%zu\ncapacity=%zu\nused=%zu\nexamined=%llu\n",
                fps, lights, frames, capacity, pool.usedCount(),
                static_cast<unsigned long long>(pool.examined()));
    std::printf("baseline_avg_us=%.3f\nbaseline_p95_us=%.3f\nbaseline_p99_us=%.3f\n"
                "baseline_max_us=%.3f\n",
                baseline.mean(), baseline.percentile(0.95), baseline.percentile(0.99),
                baseline.worst());
    std::printf("pool_avg_us=%.3f\npool_p95_us=%.3f\npool_p99_us=%.3f\npool_max_us=%.3f\n",
                pooled.mean(), pooled.percentile(0.95), pooled.percentile(0.99),
                pooled.worst());
    std::printf("selector_outputs=%zu\n", written);
    std::printf("sizeof_pool=%zu\nsizeof_selector=%zu\n", sizeof(DistantLightPool),
                sizeof(DistantLightSelector));
    return 0;
}

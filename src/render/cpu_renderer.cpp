#include "render/cpu_renderer.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>
#include <vector>

#include "core/log.hpp"
#include "physics/blackbody.hpp"
#include "physics/camera.hpp"
#include "physics/geodesic.hpp"
#include "render/tonemap.hpp"

namespace eh {
namespace {

inline uint32_t hashU32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

inline float hash01(uint32_t x) {
    return static_cast<float>(hashU32(x) & 0x00ffffffu) / 16777216.0f;
}

inline uint32_t pixelSeed(uint32_t x, uint32_t y, uint32_t sample, uint32_t seed) {
    return hashU32(x * 0x9e3779b9u ^ hashU32(y * 0x85ebca6bu ^ hashU32(sample ^ seed)));
}

TraceParams makeTraceParams(const Config& config) {
    TraceParams params;
    params.rs = kSchwarzschildRadius;
    params.diskEnabled = config.render.disk;
    params.diskInner = config.disk.innerRadius;
    params.diskOuter = config.disk.outerRadius;
    params.diskThickness = config.disk.thickness;
    params.diskOpacity = config.disk.opacity;
    params.diskPeakTemperature = config.disk.peakTemperature;
    params.diskBrightness = config.disk.brightness;
    params.diskDoppler = config.disk.doppler;
    params.stepScale = config.render.stepScale;
    params.maxSteps = static_cast<int>(config.render.maxSteps);
    return params;
}

}  // namespace

ImageRgba renderCpu(const Config& config, bool showProgress) {
    const uint32_t width = config.render.width;
    const uint32_t height = config.render.height;
    const uint32_t samples = config.render.samples;
    const auto startTime = std::chrono::steady_clock::now();

    ImageRgba image;
    image.width = width;
    image.height = height;
    image.pixels.assign(static_cast<size_t>(width) * height * 4, 0);

    const Camera camera = Camera::fromOrbit(config.camera);
    const TraceParams traceParams = makeTraceParams(config);
    const std::vector<Vec3f>& lut = blackbodyLut();
    (void)lut;  // ensure the table is built before worker threads start

    const double aspect = static_cast<double>(width) / static_cast<double>(height);
    const double invSamples = 1.0 / static_cast<double>(samples);
    const float exposure = config.render.exposure;

    std::atomic<uint32_t> nextRow{0};
    std::atomic<uint32_t> completedRows{0};
    std::atomic<uint32_t> lastPercent{0};
    const uint32_t totalRows = height;

    auto worker = [&]() {
        for (;;) {
            const uint32_t y = nextRow.fetch_add(1, std::memory_order_relaxed);
            if (y >= totalRows) {
                break;
            }
            for (uint32_t x = 0; x < width; ++x) {
                Vec3d accum{0.0, 0.0, 0.0};
                for (uint32_t s = 0; s < samples; ++s) {
                    const uint32_t seed = pixelSeed(x, y, s, config.render.seed);
                    const double jx = static_cast<double>(hash01(seed ^ 0x68bc21ebu)) - 0.5;
                    const double jy = static_cast<double>(hash01(seed ^ 0x02e5be93u)) - 0.5;
                    const double ndcX =
                        2.0 * (static_cast<double>(x) + 0.5 + jx) / width - 1.0;
                    const double ndcY =
                        1.0 - 2.0 * (static_cast<double>(y) + 0.5 + jy) / height;
                    const Vec3d localDir = camera.localRay(ndcX, ndcY, aspect);
                    const Vec3d coordDir =
                        normalize(localToCoordinate(localDir, camera.position,
                                                    kSchwarzschildRadius));
                    const TraceResult result = traceRay(camera.position, coordDir, traceParams);
                    accum += result.color;
                }
                accum *= invSamples;

                const Vec3f linear{static_cast<float>(accum.x), static_cast<float>(accum.y),
                                   static_cast<float>(accum.z)};
                const Vec3f mapped = acesTonemap(linear * exposure);
                const size_t index = (static_cast<size_t>(y) * width + x) * 4;
                image.pixels[index + 0] = quantizeSrgb(mapped.x, 1.0f);
                image.pixels[index + 1] = quantizeSrgb(mapped.y, 1.0f);
                image.pixels[index + 2] = quantizeSrgb(mapped.z, 1.0f);
                image.pixels[index + 3] = 255;
            }

            const uint32_t done = completedRows.fetch_add(1) + 1;
            if (showProgress) {
                const uint32_t percent = done * 100u / totalRows;
                if (percent >= lastPercent.load() + 2u || done == totalRows) {
                    lastPercent.store(percent);
                    const double elapsed =
                        std::chrono::duration<double>(std::chrono::steady_clock::now() -
                                                      startTime)
                            .count();
                    progress("cpu reference: %3u%%  %5.1fs  (%ux%u, %u spp)", percent,
                             elapsed, width, height, samples);
                }
            }
        }
    };

    uint32_t threadCount = std::thread::hardware_concurrency();
    threadCount = std::max(1u, std::min(threadCount, std::min(height, 64u)));
    std::vector<std::thread> threads;
    threads.reserve(threadCount);
    for (uint32_t i = 0; i < threadCount; ++i) {
        threads.emplace_back(worker);
    }
    for (auto& thread : threads) {
        thread.join();
    }
    if (showProgress) {
        finishProgress();
    }

    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();
    const double rays = static_cast<double>(width) * height * samples;
    EH_INFO("CPU reference render complete: %ux%u, %u spp, %.2f s (%.2f Mrays/s)", width,
            height, samples, seconds, rays / seconds / 1.0e6);
    return image;
}

}  // namespace eh

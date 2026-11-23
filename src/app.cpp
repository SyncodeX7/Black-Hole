#include "app.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

#include "core/log.hpp"
#include "core/math.hpp"
#include "physics/camera.hpp"
#include "render/cpu_renderer.hpp"
#include "render/image.hpp"
#include "vk/context.hpp"
#include "vk/renderer.hpp"
#include "vk/swapchain.hpp"
#include "vk/vk_common.hpp"
#include "vk/window.hpp"

namespace eh {
namespace {

std::string formatExposure(float exposure) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(2) << exposure;
    return out.str();
}

uint32_t scaledDimension(uint32_t dimension, float scale) {
    return std::max(1u, static_cast<uint32_t>(std::lround(dimension * scale)));
}

void ensureParentDirectory(const std::string& path) {
    const std::filesystem::path output(path);
    if (output.has_parent_path()) {
        std::error_code error;
        std::filesystem::create_directories(output.parent_path(), error);
        if (error) {
            vk::throwError("cannot create output directory '" + output.parent_path().string() +
                       "': " + error.message());
        }
    }
}

int listDevices() {
    std::string error;
    std::vector<vk::DeviceInfo> devices = vk::enumerateDevices(error);
    if (devices.empty()) {
        EH_ERROR("%s", error.c_str());
        return 1;
    }
    std::printf("Vulkan devices:\n");
    for (const vk::DeviceInfo& device : devices) {
        std::printf("  [%u] %s\n", device.index, device.name.c_str());
        std::printf("      %s, Vulkan %s, vendor 0x%04x, device 0x%04x%s\n",
                    vk::deviceTypeName(device.type),
                    vk::apiVersionString(device.apiVersion).c_str(), device.vendorId,
                    device.deviceId, device.usable ? "" : " [missing gfx+compute queue]");
    }
    std::printf("\nSelect one with --device N (default: best discrete/integrated GPU).\n");
    return 0;
}

int runHeadless(const Config& config) {
    ensureParentDirectory(config.output);
    const auto start = std::chrono::steady_clock::now();

    if (config.backend == Backend::Cpu) {
        const ImageRgba image = renderCpu(config, true);
        std::string error;
        if (!writePng(config.output, image, error)) {
            EH_ERROR("%s", error.c_str());
            return 1;
        }
        const double seconds =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        EH_INFO("wrote %s (%ux%u, CPU reference, %.2f s)", config.output.c_str(), image.width,
                image.height, seconds);
        return 0;
    }

    vk::Context context;
    context.createInstance({}, config.validate);
    context.createDevice(VK_NULL_HANDLE, config.deviceIndex);

    const uint32_t renderWidth = scaledDimension(config.render.width, config.render.renderScale);
    const uint32_t renderHeight = scaledDimension(config.render.height, config.render.renderScale);

    vk::RendererOptions options;
    options.targetFormat = VK_FORMAT_B8G8R8A8_UNORM;
    options.renderWidth = renderWidth;
    options.renderHeight = renderHeight;
    options.headless = true;

    vk::Renderer renderer;
    renderer.init(context, config, options);

    uint32_t total = 0;
    const auto renderStart = std::chrono::steady_clock::now();
    while (total < config.render.samples) {
        const uint32_t batch = std::min(config.render.batch, config.render.samples - total);
        renderer.accumulate(total, batch);
        total += batch;
        const double elapsed =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - renderStart).count();
        const double rate = total > 0 ? static_cast<double>(total) / elapsed : 0.0;
        progress("rendering %ux%u: %u/%u spp  (%.2f spp/s, %.1f s)", renderWidth, renderHeight,
                 total, config.render.samples, rate, elapsed);
    }
    finishProgress();

    renderer.readback(config.output, total);
    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const double rays = static_cast<double>(renderWidth) * renderHeight * total;
    EH_INFO("render complete: %ux%u, %u spp, %.2f s total (%.2f Mrays/s including setup)",
            renderWidth, renderHeight, total, seconds, rays / seconds / 1.0e6);

    renderer.shutdown();
    context.shutdown();
    return 0;
}

int runInteractive(const Config& config) {
    vk::Window window;
    std::string error;
    if (!window.init("Event Horizon", config.render.width, config.render.height, error)) {
        EH_ERROR("%s", error.c_str());
        return 1;
    }

    vk::Context context;
    const std::vector<const char*> extensions = window.vulkanInstanceExtensions();
    context.createInstance(extensions, config.validate);

    VkSurfaceKHR surface = window.createSurface(context.instance(), error);
    if (surface == VK_NULL_HANDLE) {
        EH_ERROR("%s", error.c_str());
        window.shutdown();
        return 1;
    }
    context.createDevice(surface, config.deviceIndex);

    vk::Swapchain swapchain;
    swapchain.init(context.physicalDevice(), context.device(), surface, context.queueFamily(),
                   window.width(), window.height());

    vk::RendererOptions options;
    options.targetFormat = swapchain.format();
    options.renderWidth = scaledDimension(swapchain.extent().width, config.render.renderScale);
    options.renderHeight = scaledDimension(swapchain.extent().height, config.render.renderScale);

    vk::Renderer renderer;
    renderer.init(context, config, options);
    renderer.attachSwapchain(swapchain);

    Config active = config;
    CameraConfig cameraConfig = config.camera;
    Camera camera = Camera::fromOrbit(cameraConfig);
    renderer.setScene(camera, active);

    EH_INFO("controls: drag = orbit, wheel = zoom, R = reset, +/- = exposure, "
            "space = pause, S = screenshot, Esc/Q = quit");

    uint32_t sampleCount = 0;
    bool paused = false;
    double smoothedFps = 60.0;
    auto lastFrame = std::chrono::steady_clock::now();
    auto lastTitle = lastFrame;

    auto recreateSwapchain = [&]() {
        if (window.width() < 16 || window.height() < 16) {
            return false;
        }
        context.waitIdle();
        swapchain.recreate(window.width(), window.height());
        renderer.resize(scaledDimension(swapchain.extent().width, active.render.renderScale),
                        scaledDimension(swapchain.extent().height, active.render.renderScale));
        renderer.attachSwapchain(swapchain);
        sampleCount = 0;
        return true;
    };

    bool running = true;
    while (running) {
        const vk::InputState input = window.poll();
        if (input.quit) {
            break;
        }

        bool cameraDirty = false;
        if (input.resetCamera) {
            cameraConfig = config.camera;
            cameraDirty = true;
        }
        if (input.orbitDX != 0.0f || input.orbitDY != 0.0f) {
            cameraConfig.azimuth += static_cast<double>(input.orbitDX) * 0.25;
            cameraConfig.inclination = clamp(cameraConfig.inclination -
                                                 static_cast<double>(input.orbitDY) * 0.25,
                                             1.0, 89.5);
            cameraDirty = true;
        }
        if (input.zoom != 0.0f) {
            cameraConfig.distance = clamp(
                cameraConfig.distance * std::exp(-static_cast<double>(input.zoom) * 0.12), 4.5,
                2000.0);
            cameraDirty = true;
        }
        if (input.exposureDelta != 0.0f) {
            active.render.exposure =
                clamp(active.render.exposure * std::exp(input.exposureDelta), 0.01f, 100.0f);
        }
        if (input.togglePause) {
            paused = !paused;
            EH_INFO("%s", paused ? "accumulation paused" : "accumulation resumed");
        }
        if (input.screenshot) {
            if (sampleCount == 0) {
                EH_WARN("nothing to save yet");
            } else {
                const auto stamp = std::chrono::system_clock::now().time_since_epoch().count();
                const std::string path = "screenshot-" + std::to_string(stamp) + ".png";
                renderer.readback(path, sampleCount);
            }
        }
        if (input.resized) {
            if (recreateSwapchain()) {
                EH_INFO("resized to %ux%u drawable pixels", window.width(), window.height());
            }
        }
        if (cameraDirty) {
            camera = Camera::fromOrbit(cameraConfig);
            active.camera = cameraConfig;
            sampleCount = 0;
        }
        renderer.setScene(camera, active);

        uint32_t batch = 0;
        if (!paused && sampleCount < active.render.samples) {
            batch = std::min(active.render.batch, active.render.samples - sampleCount);
        }

        const vk::FrameStatus status =
            renderer.drawFrame(sampleCount, batch, sampleCount + batch, swapchain);
        if (status == vk::FrameStatus::OutOfDate) {
            if (!recreateSwapchain()) {
                EH_WARN("swapchain out of date while the window is minimized");
            }
            continue;
        }
        sampleCount += batch;

        const auto now = std::chrono::steady_clock::now();
        const double frameSeconds =
            std::chrono::duration<double>(now - lastFrame).count();
        lastFrame = now;
        if (frameSeconds > 1.0e-4) {
            smoothedFps = smoothedFps * 0.9 + (1.0 / frameSeconds) * 0.1;
        }

        if (std::chrono::duration<double>(now - lastTitle).count() > 0.5) {
            lastTitle = now;
            std::ostringstream title;
            title << "Event Horizon | " << swapchain.extent().width << "x"
                  << swapchain.extent().height << " | " << sampleCount << "/"
                  << active.render.samples << " spp | " << std::fixed << std::setprecision(1)
                  << smoothedFps << " fps | EV " << formatExposure(active.render.exposure);
            if (paused) {
                title << " | paused";
            }
            window.setTitle(title.str());
        }
    }

    renderer.shutdown();
    swapchain.shutdown();
    context.waitIdle();
    vkDestroySurfaceKHR(context.instance(), surface, nullptr);
    window.shutdown();
    context.shutdown();
    return 0;
}

}  // namespace

int runApplication(const Config& config) {
    if (config.listDevices) {
        return listDevices();
    }
    if (config.output.empty()) {
        if (config.backend == Backend::Cpu) {
            vk::throwError("the CPU reference backend requires --output <file.png>");
        }
        return runInteractive(config);
    }
    return runHeadless(config);
}

}  // namespace eh

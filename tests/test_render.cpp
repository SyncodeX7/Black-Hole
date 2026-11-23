#include <cstdio>
#include <filesystem>
#include <string>

#include "core/config.hpp"
#include "render/cpu_renderer.hpp"
#include "render/image.hpp"
#include "test_framework.hpp"

using namespace eh;

EH_TEST(cpu_renderer_smoke) {
    Config config;
    config.backend = Backend::Cpu;
    config.render.width = 64;
    config.render.height = 36;
    config.render.samples = 1;
    config.render.stepScale = 0.12f;
    config.camera.distance = 22.0;
    config.camera.inclination = 60.0;
    config.camera.fov = 55.0;
    config.disk.opacity = 1.0;

    const ImageRgba image = renderCpu(config, false);
    EH_CHECK(image.width == 64);
    EH_CHECK(image.height == 36);
    EH_CHECK(image.pixels.size() == 64 * 36 * 4);

    size_t litPixels = 0;
    size_t brightPixels = 0;
    for (size_t i = 0; i < image.pixels.size(); i += 4) {
        const int luminance = image.pixels[i] + image.pixels[i + 1] + image.pixels[i + 2];
        if (luminance > 6) {
            ++litPixels;
        }
        if (luminance > 240) {
            ++brightPixels;
        }
        EH_CHECK(image.pixels[i + 3] == 255);
    }
    EH_CHECK(litPixels > 32);
    EH_CHECK(brightPixels > 0);
}

EH_TEST(png_roundtrip) {
    ImageRgba image;
    image.width = 3;
    image.height = 2;
    image.pixels = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255,
                    10, 20, 30, 255, 40, 50, 60, 255, 70, 80, 90, 255};
    const auto path = std::filesystem::temp_directory_path() / "event-horizon-test.png";
    std::string error;
    EH_CHECK(writePng(path.string(), image, error));
    EH_CHECK(std::filesystem::exists(path));
    EH_CHECK(std::filesystem::file_size(path) > 64);
    std::filesystem::remove(path);

    EH_CHECK(!writePng(path.string(), ImageRgba{}, error));
}

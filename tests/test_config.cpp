#include <string>
#include <vector>

#include "core/config.hpp"
#include "test_framework.hpp"

using namespace eh;

namespace {

bool parse(const std::vector<std::string>& args, Config& config) {
    std::string error;
    const bool ok = parseArgs(args, config, error);
    if (!ok) {
        std::fprintf(stderr, "unexpected parse error: %s\n", error.c_str());
    }
    return ok;
}

}  // namespace

EH_TEST(config_defaults) {
    Config config;
    config.output = "out.png";
    EH_CHECK(parse({}, config));
    EH_CHECK(config.render.width == 1280);
    EH_CHECK(config.render.height == 720);
    EH_CHECK(config.backend == Backend::Vulkan);
    EH_CHECK(config.disk.doppler == 1.0);
}

EH_TEST(config_basic_options) {
    Config config;
    EH_CHECK(parse({"--width", "640", "--height", "360", "--samples", "8",
                    "--camera-distance", "25", "--inclination", "80", "--azimuth", "10",
                    "--fov", "50", "--output", "frame.png"},
                   config));
    EH_CHECK(config.render.width == 640);
    EH_CHECK(config.render.height == 360);
    EH_CHECK(config.render.samples == 8);
    EH_CHECK_NEAR(config.camera.distance, 25.0, 1e-12);
    EH_CHECK_NEAR(config.camera.inclination, 80.0, 1e-12);
    EH_CHECK_NEAR(config.camera.fov, 50.0, 1e-12);
    EH_CHECK(config.output == "frame.png");
}

EH_TEST(config_positional_output) {
    Config config;
    EH_CHECK(parse({"render.png"}, config));
    EH_CHECK(config.output == "render.png");
}

EH_TEST(config_preset_and_override_order) {
    Config config;
    EH_CHECK(parse({"--inclination", "30", "--preset", "face-on"}, config));
    // Explicit options win over the preset regardless of order.
    EH_CHECK_NEAR(config.camera.inclination, 30.0, 1e-12);
    EH_CHECK(config.preset == "face-on");

    Config scientific;
    EH_CHECK(parse({"--preset", "scientific"}, scientific));
    EH_CHECK(!scientific.render.stars);
    EH_CHECK(scientific.disk.opacity == 1.0);
}

EH_TEST(config_individual_physics_options) {
    Config config;
    EH_CHECK(parse({"--disk-inner", "7", "--disk-outer", "30", "--disk-opacity", "0.5",
                    "--disk-temperature", "12000", "--no-doppler", "--no-disk",
                    "--no-stars", "--seed", "42"},
                   config));
    EH_CHECK_NEAR(config.disk.innerRadius, 7.0, 1e-12);
    EH_CHECK_NEAR(config.disk.outerRadius, 30.0, 1e-12);
    EH_CHECK_NEAR(config.disk.opacity, 0.5, 1e-12);
    EH_CHECK_NEAR(config.disk.peakTemperature, 12000.0, 1e-12);
    EH_CHECK_NEAR(config.disk.doppler, 0.0, 1e-12);
    EH_CHECK(!config.render.disk);
    EH_CHECK(!config.render.stars);
    EH_CHECK(config.render.seed == 42);
}

EH_TEST(config_rejects_bad_input) {
    Config config;
    std::string error;
    EH_CHECK(!parseArgs({"--width", "abc"}, config, error));
    EH_CHECK(!error.empty());
    EH_CHECK(!parseArgs({"--unknown"}, config, error));
    EH_CHECK(!parseArgs({"--width", "0"}, config, error));
    EH_CHECK(!parseArgs({"--samples", "0"}, config, error));
    EH_CHECK(!parseArgs({"--inclination", "95"}, config, error));
    EH_CHECK(!parseArgs({"--disk-inner", "2.5"}, config, error));
    EH_CHECK(!parseArgs({"--disk-opacity", "2"}, config, error));
    EH_CHECK(!parseArgs({"--preset", "nope"}, config, error));
    EH_CHECK(!parseArgs({"--output"}, config, error));
    EH_CHECK(!parseArgs({"a.png", "b.png"}, config, error));
}

EH_TEST(config_backend_selection) {
    Config config;
    EH_CHECK(parse({"--backend", "cpu", "--device", "1"}, config));
    EH_CHECK(config.backend == Backend::Cpu);
    EH_CHECK(config.deviceIndex == 1);
}

EH_TEST(config_help_and_version) {
    Config config;
    EH_CHECK(parse({"--help"}, config));
    EH_CHECK(config.showHelp);
    Config version;
    EH_CHECK(parse({"--version"}, version));
    EH_CHECK(version.showVersion);
}

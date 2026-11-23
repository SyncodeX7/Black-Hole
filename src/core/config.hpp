#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace eh {

enum class Backend { Vulkan, Cpu };

struct DiskConfig {
    /// Inner/outer truncation radii in units of M. The ISCO is at 6 M.
    double innerRadius = 6.0;
    double outerRadius = 22.0;
    /// Geometric thickness h/r used to bound integration steps near the plane.
    double thickness = 0.06;
    /// Opacity per equatorial crossing in [0, 1]. 1 = optically thick.
    double opacity = 0.92;
    /// Peak effective temperature of the Novikov-Thorne/Shakura-Sunyaev profile.
    double peakTemperature = 9500.0;
    /// Artistic multiplier on the bolometric flux.
    double brightness = 1.6;
    /// 0 disables relativistic beaming (for side-by-side physics comparisons).
    double doppler = 1.0;
};

struct CameraConfig {
    /// Distance from the hole in units of M.
    double distance = 34.0;
    /// Elevation above the disk plane in degrees.
    double inclination = 79.0;
    /// Azimuth around the hole in degrees.
    double azimuth = 34.0;
    /// Vertical field of view in degrees.
    double fov = 42.0;
};

struct RenderConfig {
    uint32_t width = 1280;
    uint32_t height = 720;
    /// Progressive accumulation target (headless: total samples per pixel).
    uint32_t samples = 128;
    /// Samples per compute dispatch. Higher values improve throughput.
    uint32_t batch = 8;
    /// Internal render resolution multiplier (1.0 = native).
    float renderScale = 1.0f;
    uint32_t maxSteps = 700;
    /// Base integration step as a fraction of the areal radius.
    float stepScale = 0.08f;
    bool stars = true;
    bool disk = true;
    float exposure = 1.0f;
    uint32_t seed = 0x9e3779b9u;
};

struct Config {
    RenderConfig render;
    CameraConfig camera;
    DiskConfig disk;
    Backend backend = Backend::Vulkan;
    int deviceIndex = -1;
    bool listDevices = false;
    bool validate = false;
    bool verbose = false;
    bool showHelp = false;
    bool showVersion = false;
    /// When non-empty, render headlessly to this PNG path.
    std::string output;
    std::string preset = "default";
};

/// Parse command-line arguments (excluding argv[0]). Returns false and fills
/// `error` on malformed input.
bool parseArgs(const std::vector<std::string>& args, Config& config, std::string& error);

/// Apply one of the named presets: default, interstellar, edge-on, face-on,
/// scientific.
bool applyPreset(Config& config, const std::string& name, std::string& error);

std::string usage();
std::string versionString();
std::string presetList();

}  // namespace eh

#include "core/config.hpp"

#include <cmath>
#include <cstdlib>
#include <sstream>

#include "core/log.hpp"
#include "core/math.hpp"

#ifndef EH_VERSION
#define EH_VERSION "dev"
#endif

namespace eh {
namespace {

bool parseDouble(const std::string& text, double& out) {
    try {
        std::size_t pos = 0;
        const double value = std::stod(text, &pos);
        if (pos != text.size() || !std::isfinite(value)) {
            return false;
        }
        out = value;
        return true;
    } catch (...) {
        return false;
    }
}

bool parseU32(const std::string& text, uint32_t& out) {
    try {
        std::size_t pos = 0;
        const unsigned long value = std::stoul(text, &pos, 0);
        if (pos != text.size() || value > 0xfffffffful) {
            return false;
        }
        out = static_cast<uint32_t>(value);
        return true;
    } catch (...) {
        return false;
    }
}

bool applyPresetInternal(Config& config, const std::string& name) {
    if (name == "default") {
        return true;
    }
    if (name == "interstellar") {
        config.camera = {32.0, 84.0, 28.0, 38.0};
        config.disk.innerRadius = 6.0;
        config.disk.outerRadius = 24.0;
        config.disk.opacity = 0.98;
        config.disk.peakTemperature = 8200.0;
        config.disk.brightness = 2.1;
        config.render.exposure = 1.15f;
        return true;
    }
    if (name == "edge-on") {
        config.camera = {30.0, 88.0, 20.0, 44.0};
        config.disk.opacity = 1.0;
        return true;
    }
    if (name == "face-on") {
        config.camera = {42.0, 18.0, 45.0, 40.0};
        config.render.exposure = 0.9f;
        return true;
    }
    if (name == "scientific") {
        config.disk.opacity = 1.0;
        config.disk.brightness = 1.0;
        config.disk.doppler = 1.0;
        config.render.stars = false;
        config.render.exposure = 1.0f;
        return true;
    }
    return false;
}

}  // namespace

bool parseArgs(const std::vector<std::string>& args, Config& config, std::string& error) {
    // Presets must be applied before individual overrides, regardless of the
    // order in which they appear on the command line.
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--preset") {
            if (i + 1 >= args.size()) {
                error = "--preset requires a name";
                return false;
            }
            if (!applyPreset(config, args[i + 1], error)) {
                return false;
            }
            config.preset = args[i + 1];
            ++i;
        } else if (args[i].starts_with("--preset=")) {
            const std::string name = args[i].substr(9);
            if (!applyPreset(config, name, error)) {
                return false;
            }
            config.preset = name;
        }
    }

    bool positionalSeen = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& arg = args[i];
        auto needValue = [&](const char* option) -> const std::string* {
            if (i + 1 >= args.size()) {
                error = std::string(option) + " requires a value";
                return nullptr;
            }
            return &args[++i];
        };
        auto number = [&](const char* option, double& target) {
            const std::string* value = needValue(option);
            if (!value) {
                return false;
            }
            if (!parseDouble(*value, target)) {
                error = std::string(option) + ": invalid number '" + *value + "'";
                return false;
            }
            return true;
        };
        auto unsignedNumber = [&](const char* option, uint32_t& target) {
            const std::string* value = needValue(option);
            if (!value) {
                return false;
            }
            if (!parseU32(*value, target)) {
                error = std::string(option) + ": invalid integer '" + *value + "'";
                return false;
            }
            return true;
        };

        if (arg == "--help" || arg == "-h") {
            config.showHelp = true;
        } else if (arg == "--version") {
            config.showVersion = true;
        } else if (arg == "--list-devices") {
            config.listDevices = true;
        } else if (arg == "--validate") {
            config.validate = true;
        } else if (arg == "--verbose" || arg == "-v") {
            config.verbose = true;
        } else if (arg == "--width") {
            if (!unsignedNumber("--width", config.render.width)) return false;
        } else if (arg == "--height") {
            if (!unsignedNumber("--height", config.render.height)) return false;
        } else if (arg == "--samples") {
            if (!unsignedNumber("--samples", config.render.samples)) return false;
        } else if (arg == "--batch") {
            if (!unsignedNumber("--batch", config.render.batch)) return false;
        } else if (arg == "--max-steps") {
            if (!unsignedNumber("--max-steps", config.render.maxSteps)) return false;
        } else if (arg == "--render-scale") {
            double v = config.render.renderScale;
            if (!number("--render-scale", v)) return false;
            config.render.renderScale = static_cast<float>(v);
        } else if (arg == "--step-scale") {
            double v = config.render.stepScale;
            if (!number("--step-scale", v)) return false;
            config.render.stepScale = static_cast<float>(v);
        } else if (arg == "--exposure") {
            double v = config.render.exposure;
            if (!number("--exposure", v)) return false;
            config.render.exposure = static_cast<float>(v);
        } else if (arg == "--seed") {
            if (!unsignedNumber("--seed", config.render.seed)) return false;
        } else if (arg == "--camera-distance") {
            if (!number("--camera-distance", config.camera.distance)) return false;
        } else if (arg == "--inclination") {
            if (!number("--inclination", config.camera.inclination)) return false;
        } else if (arg == "--azimuth") {
            if (!number("--azimuth", config.camera.azimuth)) return false;
        } else if (arg == "--fov") {
            if (!number("--fov", config.camera.fov)) return false;
        } else if (arg == "--disk-inner") {
            if (!number("--disk-inner", config.disk.innerRadius)) return false;
        } else if (arg == "--disk-outer") {
            if (!number("--disk-outer", config.disk.outerRadius)) return false;
        } else if (arg == "--disk-thickness") {
            if (!number("--disk-thickness", config.disk.thickness)) return false;
        } else if (arg == "--disk-opacity") {
            if (!number("--disk-opacity", config.disk.opacity)) return false;
        } else if (arg == "--disk-temperature") {
            if (!number("--disk-temperature", config.disk.peakTemperature)) return false;
        } else if (arg == "--disk-brightness") {
            if (!number("--disk-brightness", config.disk.brightness)) return false;
        } else if (arg == "--disk-doppler") {
            if (!number("--disk-doppler", config.disk.doppler)) return false;
        } else if (arg == "--no-doppler") {
            config.disk.doppler = 0.0;
        } else if (arg == "--no-disk") {
            config.render.disk = false;
        } else if (arg == "--no-stars") {
            config.render.stars = false;
        } else if (arg == "--preset") {
            (void)needValue("--preset");
        } else if (arg.starts_with("--preset=")) {
            // already applied
        } else if (arg == "--output" || arg == "-o") {
            const std::string* value = needValue("--output");
            if (!value) return false;
            config.output = *value;
        } else if (arg == "--backend") {
            const std::string* value = needValue("--backend");
            if (!value) return false;
            if (*value == "vulkan") {
                config.backend = Backend::Vulkan;
            } else if (*value == "cpu") {
                config.backend = Backend::Cpu;
            } else {
                error = "--backend must be 'vulkan' or 'cpu'";
                return false;
            }
        } else if (arg == "--device") {
            uint32_t device = 0;
            if (!unsignedNumber("--device", device)) return false;
            config.deviceIndex = static_cast<int>(device);
        } else if (arg.starts_with("-") && arg != "-") {
            error = "unknown option '" + arg + "'";
            return false;
        } else {
            if (positionalSeen) {
                error = "unexpected extra argument '" + arg + "'";
                return false;
            }
            config.output = arg;
            positionalSeen = true;
        }
    }

    if (config.showHelp || config.showVersion) {
        return true;
    }

    auto fail = [&](const std::string& message) {
        error = message;
        return false;
    };

    if (config.render.width < 16 || config.render.width > 16384) {
        return fail("width must be in [16, 16384]");
    }
    if (config.render.height < 16 || config.render.height > 16384) {
        return fail("height must be in [16, 16384]");
    }
    if (config.render.samples < 1 || config.render.samples > 65536) {
        return fail("samples must be in [1, 65536]");
    }
    if (config.render.batch < 1 || config.render.batch > 1024) {
        return fail("batch must be in [1, 1024]");
    }
    if (config.render.renderScale < 0.1f || config.render.renderScale > 2.0f) {
        return fail("render-scale must be in [0.1, 2.0]");
    }
    if (config.render.maxSteps < 32 || config.render.maxSteps > 100000) {
        return fail("max-steps must be in [32, 100000]");
    }
    if (config.render.stepScale < 0.005f || config.render.stepScale > 0.5f) {
        return fail("step-scale must be in [0.005, 0.5]");
    }
    if (config.render.exposure < 0.001f || config.render.exposure > 1000.0f) {
        return fail("exposure must be in [0.001, 1000]");
    }
    if (config.camera.distance < 4.0 || config.camera.distance > 5000.0) {
        return fail("camera-distance must be in [4, 5000] M");
    }
    if (config.camera.inclination < 0.1 || config.camera.inclination > 89.9) {
        return fail("inclination must be in [0.1, 89.9] degrees above the disk plane");
    }
    if (config.camera.fov < 5.0 || config.camera.fov > 150.0) {
        return fail("fov must be in [5, 150] degrees");
    }
    if (config.disk.innerRadius < 3.05) {
        return fail("disk-inner must be outside the photon sphere (>= 3.05 M)");
    }
    if (config.disk.outerRadius <= config.disk.innerRadius + 0.5) {
        return fail("disk-outer must exceed disk-inner by at least 0.5 M");
    }
    if (config.disk.thickness < 0.001 || config.disk.thickness > 0.4) {
        return fail("disk-thickness (h/r) must be in [0.001, 0.4]");
    }
    if (config.disk.opacity < 0.0 || config.disk.opacity > 1.0) {
        return fail("disk-opacity must be in [0, 1]");
    }
    if (config.disk.peakTemperature < 100.0 || config.disk.peakTemperature > 1.0e6) {
        return fail("disk-temperature must be in [100, 1e6] K");
    }
    if (config.disk.brightness < 0.0) {
        return fail("disk-brightness must be non-negative");
    }
    if (config.disk.doppler < 0.0 || config.disk.doppler > 1.0) {
        return fail("disk-doppler must be in [0, 1]");
    }
    if (config.output.empty()) {
        // Interactive mode is validated by the application (SDL availability).
    }
    return true;
}

bool applyPreset(Config& config, const std::string& name, std::string& error) {
    if (!applyPresetInternal(config, name)) {
        error = "unknown preset '" + name + "'; available: " + presetList();
        return false;
    }
    config.preset = name;
    return true;
}

std::string presetList() { return "default, interstellar, edge-on, face-on, scientific"; }

std::string versionString() {
    std::ostringstream out;
    out << "event-horizon " << EH_VERSION;
    return out.str();
}

std::string usage() {
    std::ostringstream out;
    out << "event-horizon " << EH_VERSION
        << " - general-relativistic black hole renderer\n\n"
        << "Usage:\n"
        << "  event-horizon                         open the interactive viewer\n"
        << "  event-horizon out.png --samples 512   render a still image headlessly\n\n"
        << "Output:\n"
        << "  -o, --output PATH        write a PNG and exit (otherwise interactive)\n"
        << "  --backend vulkan|cpu     GPU renderer (default) or CPU physics reference\n"
        << "  --device N               select Vulkan physical device\n"
        << "  --list-devices           enumerate Vulkan devices and exit\n\n"
        << "Image:\n"
        << "  --width N --height N     output resolution (default 1280x720)\n"
        << "  --samples N              accumulated samples per pixel (default 128)\n"
        << "  --batch N                samples per compute dispatch (default 8)\n"
        << "  --render-scale F         internal resolution multiplier (default 1.0)\n"
        << "  --exposure F             tone-mapping exposure (default 1.0)\n"
        << "  --seed N                 jitter seed\n\n"
        << "Camera (units: M, degrees):\n"
        << "  --camera-distance F      observer radius (default 34)\n"
        << "  --inclination F          elevation above the disk plane (default 79)\n"
        << "  --azimuth F              azimuth around the hole (default 34)\n"
        << "  --fov F                  vertical field of view (default 42)\n\n"
        << "Accretion disk:\n"
        << "  --disk-inner F           inner truncation radius, >= 3.05 (default 6 = ISCO)\n"
        << "  --disk-outer F           outer radius (default 22)\n"
        << "  --disk-thickness F       h/r step guard (default 0.06)\n"
        << "  --disk-opacity F         opacity per crossing in [0,1] (default 0.92)\n"
        << "  --disk-temperature F     peak effective temperature in K (default 9500)\n"
        << "  --disk-brightness F      bolometric gain (default 1.6)\n"
        << "  --disk-doppler F         relativistic beaming strength [0,1]\n"
        << "  --no-doppler             disable Doppler beaming\n"
        << "  --no-disk                render the lensed starfield only\n"
        << "  --no-stars               disable the background starfield\n\n"
        << "Presets:\n"
        << "  --preset NAME            " << presetList() << "\n\n"
        << "Rendering:\n"
        << "  --max-steps N            integration step limit (default 700)\n"
        << "  --step-scale F           RK4 step / radius (default 0.08)\n"
        << "  --validate               enable Vulkan validation layers\n"
        << "  --verbose                verbose logging\n"
        << "  --help, --version\n\n"
        << "Interactive controls:\n"
        << "  drag  orbit camera        wheel  zoom        R  reset camera\n"
        << "  + / - exposure            space  pause/resume accumulation\n"
        << "  S     save screenshot     Esc/Q  quit\n\n"
        << "Physics notes:\n"
        << "  Units are G = c = M = 1, so the event horizon is r_s = 2 and the\n"
        << "  photon sphere is r = 3. Light paths are integrated as null geodesics\n"
        << "  of the Schwarzschild metric. The disk uses a Shakura-Sunyaev\n"
        << "  temperature profile with relativistic Doppler and gravitational shifts.\n";
    return out.str();
}

}  // namespace eh

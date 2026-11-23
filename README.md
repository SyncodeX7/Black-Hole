# Event‑Horizon – General‑Relativistic Black‑Hole Renderer

A real‑time, physically‑based visualizer of light (null geodesics) around a Schwarzschild black hole. The project integrates exact orbit equations on the GPU (Vulkan) with a CPU fallback, renders an optically thin accretion disk using a Shakura‑Sunyaev temperature profile, and adds relativistic Doppler beaming, gravitational red‑shift, and a procedurally generated starfield.

## Features
- **Accurate null‑geodesic integration** (RK4) of the Schwarzschild metric.
- **GPU‑accelerated Vulkan renderer** (fallback CPU version for debugging).
- **Configurable accretion disk** (inner/outer radii, thickness, opacity, temperature, brightness, Doppler beaming).
- **Procedural sky** with star layers and nebulae.
- **Interactive SDL2 viewer** (orbit‑camera, zoom, exposure, screenshot).
- **Head‑less mode** to produce PNG renders in CI pipelines.
- **Comprehensive test suite** covering physics, disk colour, geodesic behaviour, and optics.

## Quick start
```bash
# Build (requires CMake, a C++20 compiler, Vulkan SDK and GLM)
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)

# Interactive viewer (default preset)
./build/event-horizon

# Head‑less render (example – yellowish disk with bright Einstein ring)
./build/event-horizon out.png \
    --preset interstellar \
    --samples 256 \
    --disk-temperature 8000 \
    --disk-brightness 2.5 \
    --exposure 1.8
```

## Command‑line options (selected)
| Flag | Description |
|------|-------------|
| `--output <path>` | Write PNG and exit (head‑less). |
| `--backend vulkan|cpu` | Choose GPU or CPU renderer. |
| `--preset NAME` | Pre‑defined camera/disk presets (`default`, `interstellar`, `edge‑on`, `face‑on`, `scientific`). |
| `--disk‑temperature <K>` | Peak temperature of the disk (lower → warmer, more yellow). |
| `--disk‑brightness <factor>` | Multiplicative boost for disk radiance. |
| `--exposure <factor>` | Tone‑mapping exposure. |
| `--samples <N>` | Number of samples per pixel (higher = less noise). |
| `--width <px> --height <px>` | Output resolution. |

## Example render (yellowish disk)
The command above produces a 1280 × 720 PNG with a warm‑yellow accretion disk and a bright Einstein ring. See `out_yellow.png` included in the repository.

## Development & testing
```bash
# Run unit tests
ctest --test-dir build --output-on-failure
```
Tests verify disk temperature, orbital speed, photon‑sphere behaviour, red‑shift calculations, and more.

## License
MIT – see `LICENSE` for details.

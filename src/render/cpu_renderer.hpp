#pragma once

#include <string>
#include <vector>

#include "core/config.hpp"
#include "render/image.hpp"

namespace eh {

/// Render a still using the CPU reference geodesic integrator. Intended for
/// validation, CI, and side-by-side physics checks; it is not optimised for
/// interactive rates. Background stars are intentionally omitted so that the
/// output isolates the lensed disk (the GPU path adds the sky).
ImageRgba renderCpu(const Config& config, bool showProgress);

}  // namespace eh

#pragma once

#include "core/config.hpp"
#include "core/math.hpp"

namespace eh {

/// A pinhole camera on a circular orbit around the hole. The stored basis is
/// orthonormal and expressed in Schwarzschild coordinate components at the
/// observer's position; the geodesic integrator applies the static-observer
/// tetrad correction to the radial component of each ray.
struct Camera {
    Vec3d position;
    Vec3d forward;
    Vec3d right;
    Vec3d up;
    double tanHalfFov = 0.0;

    static Camera fromOrbit(const CameraConfig& config);

    /// Local (orthonormal-frame) direction for normalised image coordinates
    /// ndcX in [-1, 1] (left to right) and ndcY in [-1, 1] (bottom to top).
    Vec3d localRay(double ndcX, double ndcY, double aspect) const;
};

}  // namespace eh

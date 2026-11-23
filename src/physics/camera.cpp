#include "physics/camera.hpp"

#include <cmath>

namespace eh {

Camera Camera::fromOrbit(const CameraConfig& config) {
    const double elevation = config.inclination * kDegToRad;
    const double azimuth = config.azimuth * kDegToRad;

    Camera camera;
    camera.position = config.distance * Vec3d{std::cos(elevation) * std::cos(azimuth),
                                              std::sin(elevation),
                                              std::cos(elevation) * std::sin(azimuth)};
    camera.forward = normalize(-camera.position);

    Vec3d worldUp{0.0, 1.0, 0.0};
    if (std::abs(dot(camera.forward, worldUp)) > 0.9995) {
        worldUp = {0.0, 0.0, 1.0};
    }
    camera.right = normalize(cross(camera.forward, worldUp));
    camera.up = normalize(cross(camera.right, camera.forward));
    camera.tanHalfFov = std::tan(0.5 * config.fov * kDegToRad);
    return camera;
}

Vec3d Camera::localRay(double ndcX, double ndcY, double aspect) const {
    const Vec3d direction = forward + right * (ndcX * aspect * tanHalfFov) +
                            up * (ndcY * tanHalfFov);
    return normalize(direction);
}

}  // namespace eh

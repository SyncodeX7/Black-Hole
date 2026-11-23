#include <cmath>
#include <limits>

#include "core/math.hpp"
#include "physics/blackbody.hpp"
#include "physics/camera.hpp"
#include "physics/geodesic.hpp"
#include "test_framework.hpp"

using namespace eh;

EH_TEST(disk_temperature_profile) {
    constexpr double rIn = 6.0;
    constexpr double peakK = 9500.0;
    EH_CHECK_NEAR(diskTemperature(rIn, rIn, peakK), 0.0, 1.0e-12);
    EH_CHECK(diskTemperature(5.0, rIn, peakK) == 0.0);

    const double rPeak = (49.0 / 36.0) * rIn;
    EH_CHECK_NEAR(diskTemperature(rPeak, rIn, peakK), peakK, 1.0e-6);
    EH_CHECK(diskTemperature(0.5 * (rIn + rPeak), rIn, peakK) < peakK);
    EH_CHECK(diskTemperature(rPeak * 2.0, rIn, peakK) < peakK);
    EH_CHECK(diskTemperature(rPeak * 4.0, rIn, peakK) < diskTemperature(rPeak * 2.0, rIn, peakK));
    EH_CHECK(diskTemperature(80.0, rIn, peakK) > 0.0);
}

EH_TEST(camera_basis_and_center_ray) {
    CameraConfig config;
    config.distance = 34.0;
    config.inclination = 63.0;
    config.azimuth = 27.0;
    config.fov = 42.0;
    const Camera camera = Camera::fromOrbit(config);

    EH_CHECK_NEAR(length(camera.position), 34.0, 1.0e-12);
    EH_CHECK_NEAR(dot(camera.forward, camera.right), 0.0, 1.0e-12);
    EH_CHECK_NEAR(dot(camera.forward, camera.up), 0.0, 1.0e-12);
    EH_CHECK_NEAR(dot(camera.right, camera.up), 0.0, 1.0e-12);
    EH_CHECK_NEAR(length(camera.forward), 1.0, 1.0e-12);
    EH_CHECK_NEAR(length(camera.right), 1.0, 1.0e-12);
    EH_CHECK_NEAR(length(camera.up), 1.0, 1.0e-12);

    const Vec3d center = camera.localRay(0.0, 0.0, 16.0 / 9.0);
    EH_CHECK_NEAR(dot(center, camera.forward), 1.0, 1.0e-12);
}

EH_TEST(static_observer_redshift_at_isco) {
    // A transverse photon emitted at the ISCO is gravitationally redshifted by
    // sqrt(1 - 3M/r) = sqrt(1/2).
    const Vec3d position{6.0, 0.0, 0.0};
    const Vec3d transverse{0.0, 1.0, 0.0};
    const double g = dopplerFactor(position, transverse, 2.0, 1.0);
    EH_CHECK_NEAR(g, std::sqrt(0.5), 1.0e-12);

    // Fade the orbital motion: only the gravitational part remains.
    const double gStatic = dopplerFactor(position, transverse, 2.0, 0.0);
    EH_CHECK_NEAR(gStatic, std::sqrt(0.5), 1.0e-12);

    // Prograde side approaching/receding.
    const Vec3d phiHat = normalize(cross(Vec3d{0.0, 1.0, 0.0}, normalize(position)));
    const double gApproach = dopplerFactor(position, phiHat, 2.0, 1.0);
    const double gRecede = dopplerFactor(position, -phiHat, 2.0, 1.0);
    EH_CHECK_NEAR(gApproach, std::sqrt(0.5) / 0.5, 1.0e-12);
    EH_CHECK_NEAR(gRecede, std::sqrt(0.5) / 1.5, 1.0e-12);
    EH_CHECK(gApproach > gRecede);
}

EH_TEST(circular_orbital_speed) {
    EH_CHECK_NEAR(orbitalSpeed(6.0, 2.0), 0.5, 1.0e-12);
    EH_CHECK(orbitalSpeed(4.0, 2.0) > 0.5);
    EH_CHECK(orbitalSpeed(2.0, 2.0) == 0.0);
    EH_CHECK(!std::isfinite(orbitalSpeed(1.9, 2.0)) ||
             orbitalSpeed(1.9, 2.0) == 0.0);  // inside the horizon is undefined
}

EH_TEST(photon_sphere_circular_orbit) {
    TraceParams params;
    params.diskEnabled = false;
    params.stepScale = 0.01;
    params.maxSteps = 120;
    params.escapeRadius = 100.0;

    const TraceResult result = traceRay(Vec3d{3.0, 0.0, 0.0}, Vec3d{0.0, 0.0, 1.0}, params);
    EH_CHECK(!result.captured);
    EH_CHECK(!result.escaped);
    EH_CHECK(result.steps == 120);
    EH_CHECK(result.minRadius > 2.999);
    EH_CHECK(result.maxRadius < 3.001);
}

EH_TEST(critical_impact_parameter) {
    TraceParams params;
    params.diskEnabled = false;
    params.stepScale = 0.02;
    params.maxSteps = 60000;
    params.escapeRadius = 2000.0;

    auto rayAtImpactParameter = [&](double b) {
        const double r0 = 1000.0;
        const double theta = std::asin(b / r0);
        const Vec3d origin{0.0, 0.0, r0};
        const Vec3d direction{-std::sin(theta), 0.0, -std::cos(theta)};
        return traceRay(origin, direction, params);
    };

    // Schwarzschild critical impact parameter b_c = 3 sqrt(3) M = 5.196...
    const TraceResult captured = rayAtImpactParameter(5.0);
    const TraceResult escaped = rayAtImpactParameter(5.35);
    EH_CHECK(captured.captured);
    EH_CHECK(!escaped.captured);
    EH_CHECK(escaped.escaped);
}

EH_TEST(weak_field_deflection) {
    TraceParams params;
    params.diskEnabled = false;
    params.stepScale = 0.02;
    params.maxSteps = 20000;
    params.escapeRadius = 2000.0;

    const double r0 = 1000.0;
    const double b = 20.0;  // M = 1
    const double theta = std::asin(b / r0);
    const Vec3d origin{0.0, 0.0, r0};
    const Vec3d direction = normalize(Vec3d{-std::sin(theta), 0.0, -std::cos(theta)});
    const TraceResult result = traceRay(origin, direction, params);

    EH_CHECK(result.escaped);
    const double cosine = clamp(dot(direction, result.escapeDirection), -1.0, 1.0);
    const double deflection = std::acos(cosine);
    // First-order Einstein deflection would be 4M/b = 0.2 rad. At this impact
    // parameter the exact quadrature of the Schwarzschild orbit equation gives
    // 0.236096 rad (checked independently); the RK4 path should match it.
    EH_CHECK_NEAR(deflection, 0.236096, 0.002);
}

EH_TEST(disk_crossing_and_redshift) {
    CameraConfig cameraConfig;
    cameraConfig.distance = 30.0;
    cameraConfig.inclination = 55.0;
    cameraConfig.azimuth = 0.0;
    cameraConfig.fov = 42.0;
    const Camera camera = Camera::fromOrbit(cameraConfig);

    // Aim at a point on the disk; the geodesic should cross the equatorial
    // plane inside the disk annulus.
    const Vec3d target{10.0, 0.0, 0.0};
    const Vec3d coordinateDirection = normalize(target - camera.position);
    const Vec3d localDir =
        coordinateToLocal(coordinateDirection, camera.position, kSchwarzschildRadius);

    TraceParams params;
    params.diskEnabled = true;
    params.diskInner = 6.0;
    params.diskOuter = 22.0;
    params.diskOpacity = 1.0;
    params.maxSteps = 4000;

    const TraceResult result =
        traceRay(camera.position, normalize(localToCoordinate(localDir, camera.position, 2.0)),
                 params);
    EH_CHECK(result.hitDisk);
    const double hitRadius = length(result.firstHit);
    EH_CHECK(hitRadius > 6.0);
    EH_CHECK(hitRadius < 22.0);
    EH_CHECK(result.firstRedshift > 0.1);
    EH_CHECK(result.firstRedshift < 4.0);
    EH_CHECK(result.color.x > 0.0 || result.color.y > 0.0 || result.color.z > 0.0);
}

EH_TEST(no_disk_ray_is_captured_or_escapes) {
    TraceParams params;
    params.diskEnabled = false;
    params.stepScale = 0.05;
    params.maxSteps = 2000;
    const TraceResult result = traceRay(Vec3d{30.0, 0.0, 0.0}, Vec3d{-0.1, 0.0, -1.0}, params);
    EH_CHECK(result.captured || result.escaped);
    EH_CHECK(!result.hitDisk);
}

EH_TEST(blackbody_colour_temperature) {
    const auto& lut = blackbodyLut();
    EH_CHECK(lut.size() == kBlackbodyLutSize);

    const Vec3f cool = blackbodyRgb(lut.data(), kBlackbodyLutSize, 3000.0);
    const Vec3f neutral = blackbodyRgb(lut.data(), kBlackbodyLutSize, 6500.0);
    const Vec3f hot = blackbodyRgb(lut.data(), kBlackbodyLutSize, 15000.0);

    EH_CHECK(cool.x > cool.z * 1.5f);
    EH_CHECK(hot.z > hot.x);
    EH_CHECK(neutral.x > 0.5f);
    EH_CHECK(neutral.y > 0.5f);
    EH_CHECK(neutral.z > 0.5f);

    // LUT entries are normalised to unit luminance by construction.
    for (double t : {4000.0, 6500.0, 12000.0, 30000.0}) {
        const Vec3f rgb = blackbodyRgb(lut.data(), kBlackbodyLutSize, t);
        EH_CHECK_NEAR(rgb.y, 1.0, 1.0e-4);
        EH_CHECK(std::isfinite(rgb.x) && std::isfinite(rgb.y) && std::isfinite(rgb.z));
    }
}

EH_TEST(planck_monotonic_in_temperature) {
    constexpr double lambda = 500.0e-9;
    EH_CHECK(planckRadiance(lambda, 3000.0) < planckRadiance(lambda, 6000.0));
    EH_CHECK(planckRadiance(lambda, 6000.0) < planckRadiance(lambda, 12000.0));
    EH_CHECK(planckRadiance(lambda, 0.0) == 0.0);
}

EH_TEST(local_tetrad_roundtrip) {
    const Vec3d position{7.0, -2.0, 3.0};
    const double rs = 2.0;
    const Vec3d local = normalize(Vec3d{0.3, -0.8, 0.5});
    const Vec3d coordinate = localToCoordinate(local, position, rs);
    const Vec3d recovered = coordinateToLocal(coordinate, position, rs);
    EH_CHECK_NEAR(dot(local, recovered), 1.0, 1.0e-12);
}

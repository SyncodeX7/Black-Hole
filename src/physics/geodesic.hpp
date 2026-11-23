#pragma once

#include "core/math.hpp"

namespace eh {

/// Parameters of the CPU reference geodesic integrator. The GPU shader mirrors
/// these equations; tests and the `--backend cpu` renderer keep them honest.
struct TraceParams {
    double rs = kSchwarzschildRadius;
    bool diskEnabled = true;
    double diskInner = 6.0;
    double diskOuter = 22.0;
    double diskThickness = 0.06;
    double diskOpacity = 0.92;
    double diskPeakTemperature = 9500.0;
    double diskBrightness = 1.6;
    double diskDoppler = 1.0;
    double stepScale = 0.08;
    int maxSteps = 700;
    /// 0 selects an automatic value based on the camera and disk radii.
    double escapeRadius = 0.0;
};

struct TraceResult {
    Vec3d color;            ///< linear radiance accumulated along the ray
    int steps = 0;
    bool captured = false;  ///< crossed the event horizon
    bool escaped = false;   ///< reached the far boundary
    bool hitDisk = false;
    double firstRedshift = 0.0;
    double minRadius = 0.0;
    double maxRadius = 0.0;
    Vec3d firstHit{};       ///< first disk intersection (coordinate position)
    Vec3d escapeDirection{};
};

struct DiskEmission {
    Vec3f rgb;          ///< unit-luminance blackbody chromaticity
    double temperature;  ///< observed temperature (K)
    double redshift;     ///< g = nu_observed / nu_emitted
    double flux;         ///< (T_obs / T_ref)^4 * brightness
};

/// Integrate a null geodesic of the Schwarzschild metric in the Cartesian
/// chart used by the renderer.
///
/// The orbit equation is written as
///   d^2 x / dlambda^2 = -(3/2) r_s h^2 x / r^5,
/// with h^2 = |x cross dx/dlambda|^2 conserved along the ray. This reproduces
/// the exact Binet equation d^2u/dphi^2 + u = (3/2) r_s u^2 for photons.
TraceResult traceRay(const Vec3d& origin, const Vec3d& coordinateDirection,
                     const TraceParams& params);

/// Shakura-Sunyaev / Novikov-Thorne effective temperature profile with a
/// zero-torque inner boundary, normalised so the maximum equals `peakK`.
/// T(r) ~ (r_in/r)^(3/4) (1 - sqrt(r_in/r))^(1/4); maximum at r = 49/36 r_in.
double diskTemperature(double r, double innerRadius, double peakK);

/// Local orbital speed of a circular geodesic measured by a static observer.
/// beta = sqrt(M/r) / sqrt(1 - r_s/r) with M = r_s/2.
double orbitalSpeed(double r, double rs);

/// Relativistic frequency ratio g = nu_obs / nu_em for a Keplerian emitter.
/// `photonToObserver` is the coordinate direction of photon propagation at the
/// emission point (i.e. towards the camera). `dopplerScale` in [0,1] fades the
/// orbital motion for comparison renders.
double dopplerFactor(const Vec3d& position, const Vec3d& photonToObserver, double rs,
                     double dopplerScale);

/// Evaluate the disk's observed colour and flux at a crossing point.
DiskEmission evaluateDiskEmission(const Vec3d& position, const Vec3d& photonToObserver,
                                  const TraceParams& params);

}  // namespace eh

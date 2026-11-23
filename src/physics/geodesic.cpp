#include "physics/geodesic.hpp"

#include <algorithm>
#include <cmath>

#include "physics/blackbody.hpp"

namespace eh {
namespace {

Vec3d geodesicAcceleration(const Vec3d& position, double h2, double rs) {
    const double r2 = dot(position, position);
    const double r = std::sqrt(r2);
    if (r < 1.0e-6) {
        return {0.0, 0.0, 0.0};
    }
    const double invR5 = 1.0 / (r2 * r2 * r);
    return position * (-1.5 * rs * h2 * invR5);
}

void rk4Step(const Vec3d& x, const Vec3d& v, double h, double h2, double rs, Vec3d& xOut,
             Vec3d& vOut) {
    const Vec3d k1x = v;
    const Vec3d k1v = geodesicAcceleration(x, h2, rs);

    const Vec3d x2 = x + k1x * (0.5 * h);
    const Vec3d v2 = v + k1v * (0.5 * h);
    const Vec3d k2x = v2;
    const Vec3d k2v = geodesicAcceleration(x2, h2, rs);

    const Vec3d x3 = x + k2x * (0.5 * h);
    const Vec3d v3 = v + k2v * (0.5 * h);
    const Vec3d k3x = v3;
    const Vec3d k3v = geodesicAcceleration(x3, h2, rs);

    const Vec3d x4 = x + k3x * h;
    const Vec3d v4 = v + k3v * h;
    const Vec3d k4x = v4;
    const Vec3d k4v = geodesicAcceleration(x4, h2, rs);

    xOut = x + (k1x + k2x * 2.0 + k3x * 2.0 + k4x) * (h / 6.0);
    vOut = v + (k1v + k2v * 2.0 + k3v * 2.0 + k4v) * (h / 6.0);
}

}  // namespace

double diskTemperature(double r, double innerRadius, double peakK) {
    if (r <= innerRadius || innerRadius <= 0.0) {
        return 0.0;
    }
    const double x = innerRadius / r;
    const double shape =
        std::pow(x, 0.75) * std::pow(std::max(0.0, 1.0 - std::sqrt(x)), 0.25);
    // Peak of the profile: r/r_in = 49/36.
    constexpr double xPeak = 49.0 / 36.0;
    const double peakShape =
        std::pow(1.0 / xPeak, 0.75) * std::pow(1.0 - std::sqrt(1.0 / xPeak), 0.25);
    return peakK * shape / peakShape;
}

double orbitalSpeed(double r, double rs) {
    if (r <= rs) {
        return 0.0;
    }
    const double mass = 0.5 * rs;
    return std::sqrt(mass / r) / std::sqrt(std::max(1.0e-9, 1.0 - rs / r));
}

double dopplerFactor(const Vec3d& position, const Vec3d& photonToObserver, double rs,
                     double dopplerScale) {
    const double r = length(position);
    if (r <= rs * 1.001) {
        return 0.0;
    }
    const Vec3d radial = position / r;
    const Vec3d phiHat = normalize(cross(Vec3d{0.0, 1.0, 0.0}, radial));
    const double beta = orbitalSpeed(r, rs) * clamp(dopplerScale, 0.0, 1.0);
    const Vec3d localPhoton = coordinateToLocal(photonToObserver, position, rs);
    const double denominator = 1.0 - dot(phiHat * beta, localPhoton);
    // g = sqrt(1 - 3M/r) / (1 - beta . n); 3M = 1.5 r_s.
    const double gravitational = std::sqrt(std::max(0.0, 1.0 - 1.5 * rs / r));
    return gravitational / std::max(denominator, 0.05);
}

DiskEmission evaluateDiskEmission(const Vec3d& position, const Vec3d& photonToObserver,
                                  const TraceParams& params) {
    DiskEmission result{};
    const double r = length(position);
    const double emittedTemperature =
        diskTemperature(r, params.diskInner, params.diskPeakTemperature);
    result.redshift =
        dopplerFactor(position, photonToObserver, params.rs, params.diskDoppler);
    result.temperature = emittedTemperature * result.redshift;
    result.flux = std::pow(result.temperature / kTemperatureReference, 4.0) *
                  params.diskBrightness;
    result.rgb = blackbodyRgb(blackbodyLut().data(), kBlackbodyLutSize, result.temperature);
    return result;
}

TraceResult traceRay(const Vec3d& origin, const Vec3d& coordinateDirection,
                     const TraceParams& params) {
    TraceResult result;
    const double rs = params.rs;
    const double horizon = rs * 1.02;

    Vec3d x = origin;
    Vec3d v = normalize(coordinateDirection);
    const Vec3d angularMomentum = cross(x, v);
    const double h2 = dot(angularMomentum, angularMomentum);

    const double originRadius = length(origin);
    double escapeRadius = params.escapeRadius;
    if (escapeRadius <= 0.0) {
        escapeRadius = std::max({100.0, 2.5 * originRadius, 4.0 * params.diskOuter});
    }

    double transmittance = 1.0;
    bool firstHit = true;
    result.minRadius = originRadius;
    result.maxRadius = originRadius;

    for (int step = 0; step < params.maxSteps; ++step) {
        result.steps = step + 1;
        const double r = length(x);
        result.minRadius = std::min(result.minRadius, r);
        result.maxRadius = std::max(result.maxRadius, r);
        if (r <= horizon) {
            result.captured = true;
            break;
        }
        if (r > escapeRadius && dot(x, v) > 0.0) {
            result.escaped = true;
            result.escapeDirection = normalize(v);
            break;
        }

        double h = params.stepScale * r;
        if (params.diskEnabled && r < params.diskOuter * 1.4) {
            // Resolve multiple crossings of the equatorial plane accurately.
            h = std::min(h, 0.035 * r);
            const double ry = std::abs(x.y);
            const double thickness = params.diskThickness * std::max(r, 0.1);
            const double guard = 4.0 * thickness + 0.2 * r;
            if (ry < guard) {
                h = std::min(h, std::max(0.01 * r, 0.5 * ry + 0.15 * thickness));
            }
        }
        h = std::min(h, 5.0);

        Vec3d xNext;
        Vec3d vNext;
        rk4Step(x, v, h, h2, rs, xNext, vNext);

        if (params.diskEnabled && x.y * xNext.y < 0.0) {
            const double t = x.y / (x.y - xNext.y);
            const Vec3d crossing = mix(x, xNext, t);
            const double rc = length(crossing);
            if (rc > params.diskInner && rc < params.diskOuter && rc > horizon * 1.01) {
                const Vec3d velocity = normalize(mix(v, vNext, t));
                // The integrator marches away from the camera; photons actually
                // propagate towards it.
                const DiskEmission emission = evaluateDiskEmission(crossing, -velocity, params);
                if (firstHit) {
                    result.firstHit = crossing;
                    result.firstRedshift = emission.redshift;
                    firstHit = false;
                }
                result.hitDisk = true;
                const double weight = transmittance * params.diskOpacity;
                result.color += Vec3d(emission.rgb.x, emission.rgb.y, emission.rgb.z) *
                                (weight * emission.flux);
                transmittance *= (1.0 - params.diskOpacity);
                if (transmittance < 0.01) {
                    break;
                }
            }
        }

        x = xNext;
        v = vNext;

        if (length(x) <= horizon) {
            result.captured = true;
            break;
        }
    }

    return result;
}

}  // namespace eh

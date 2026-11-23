#include "physics/blackbody.hpp"

#include <algorithm>
#include <cmath>
#include <mutex>

namespace eh {
namespace {

constexpr double kPlanckH = 6.62607015e-34;   // J s
constexpr double kSpeedOfLight = 2.99792458e8;  // m / s
constexpr double kBoltzmann = 1.380649e-23;     // J / K

double gaussianLobe(double x, double mu, double sigmaLeft, double sigmaRight) {
    const double sigma = x < mu ? sigmaLeft : sigmaRight;
    const double t = (x - mu) / sigma;
    return std::exp(-0.5 * t * t);
}

}  // namespace

double planckRadiance(double lambdaMetres, double temperatureK) {
    if (lambdaMetres <= 0.0 || temperatureK <= 0.0) {
        return 0.0;
    }
    const double lambda2 = lambdaMetres * lambdaMetres;
    const double lambda5 = lambda2 * lambda2 * lambdaMetres;
    const double numerator = 2.0 * kPlanckH * kSpeedOfLight * kSpeedOfLight;
    const double exponent =
        kPlanckH * kSpeedOfLight / (lambdaMetres * kBoltzmann * temperatureK);
    // Avoid overflow for the Wien tail at short wavelengths / low temperature.
    const double denominator = std::expm1(std::min(exponent, 700.0));
    return (numerator / lambda5) / denominator;
}

Vec3d cie1931(double wavelengthNm) {
    const double x = 1.056 * gaussianLobe(wavelengthNm, 599.8, 37.9, 31.0) +
                     0.362 * gaussianLobe(wavelengthNm, 442.0, 16.0, 26.7) -
                     0.065 * gaussianLobe(wavelengthNm, 501.1, 20.4, 26.2);
    const double y = 0.821 * gaussianLobe(wavelengthNm, 568.8, 46.9, 40.5) +
                     0.286 * gaussianLobe(wavelengthNm, 530.9, 16.3, 31.1);
    const double z = 1.217 * gaussianLobe(wavelengthNm, 437.0, 11.8, 36.0) +
                     0.681 * gaussianLobe(wavelengthNm, 459.0, 26.0, 13.8);
    return {x, y, z};
}

Vec3f xyzToSrgb(const Vec3d& xyz) {
    Vec3f rgb;
    rgb.x = static_cast<float>(3.2406 * xyz.x - 1.5372 * xyz.y - 0.4986 * xyz.z);
    rgb.y = static_cast<float>(-0.9689 * xyz.x + 1.8758 * xyz.y + 0.0415 * xyz.z);
    rgb.z = static_cast<float>(0.0557 * xyz.x - 0.2040 * xyz.y + 1.0570 * xyz.z);
    rgb.x = std::max(rgb.x, 0.0f);
    rgb.y = std::max(rgb.y, 0.0f);
    rgb.z = std::max(rgb.z, 0.0f);
    return rgb;
}

void buildBlackbodyLut(std::vector<Vec3f>& lut) {
    lut.resize(kBlackbodyLutSize);
    const double logMin = std::log(kBlackbodyMinK);
    const double logMax = std::log(kBlackbodyMaxK);
    for (uint32_t i = 0; i < kBlackbodyLutSize; ++i) {
        const double t = static_cast<double>(i) / (kBlackbodyLutSize - 1);
        const double temperature = std::exp(logMin + t * (logMax - logMin));
        Vec3d xyz{0.0, 0.0, 0.0};
        // 1 nm quadrature over the visible band. The Planck function is smooth
        // and the CMFs are band-limited, so this is far below display precision.
        for (int nm = 360; nm <= 830; ++nm) {
            const double lambda = nm * 1.0e-9;
            const double radiance = planckRadiance(lambda, temperature);
            const Vec3d cmf = cie1931(nm);
            xyz.x += radiance * cmf.x;
            xyz.y += radiance * cmf.y;
            xyz.z += radiance * cmf.z;
        }
        Vec3f rgb = xyzToSrgb(xyz);
        const float luminance = rgb.y;
        if (luminance > 1.0e-12f) {
            rgb = rgb / luminance;
        } else {
            rgb = {1.0f, 0.0f, 0.0f};
        }
        lut[i] = rgb;
    }
}

Vec3f blackbodyRgb(const Vec3f* lut, uint32_t lutSize, double temperatureK) {
    if (lut == nullptr || lutSize < 2) {
        return {1.0f, 1.0f, 1.0f};
    }
    const double clamped = clamp(temperatureK, kBlackbodyMinK, kBlackbodyMaxK);
    const double u = (std::log(clamped) - std::log(kBlackbodyMinK)) /
                     (std::log(kBlackbodyMaxK) - std::log(kBlackbodyMinK));
    const double f = u * static_cast<double>(lutSize - 1);
    const uint32_t i = static_cast<uint32_t>(f);
    const uint32_t j = std::min(i + 1, lutSize - 1);
    const float frac = static_cast<float>(f - static_cast<double>(i));
    return mix(lut[i], lut[j], frac);
}

const std::vector<Vec3f>& blackbodyLut() {
    static std::vector<Vec3f> lut;
    static std::once_flag once;
    std::call_once(once, [] { buildBlackbodyLut(lut); });
    return lut;
}

}  // namespace eh

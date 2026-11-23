#pragma once

#include <cstdint>
#include <vector>

#include "core/math.hpp"

namespace eh {

/// Number of entries in the temperature -> linear-sRGB lookup table.
inline constexpr uint32_t kBlackbodyLutSize = 1024;
inline constexpr double kBlackbodyMinK = 500.0;
inline constexpr double kBlackbodyMaxK = 100000.0;
/// Reference temperature for bolometric flux normalisation.
inline constexpr double kTemperatureReference = 10000.0;

/// Build a LUT of linear-sRGB chromaticities for blackbody radiators.
///
/// Each entry is normalised to unit CIE Y (luminance), so the stored colour is
/// a chromaticity and brightness must be applied separately as sigma*T^4.
/// The spectrum is integrated against the CIE 1931 2-degree observer
/// (Wyman et al. multi-lobe analytic fit) and converted with the sRGB matrix.
void buildBlackbodyLut(std::vector<Vec3f>& lut);

/// Sample the LUT with logarithmic interpolation. Returns unit-luminance RGB.
Vec3f blackbodyRgb(const Vec3f* lut, uint32_t lutSize, double temperatureK);

/// Convenience wrapper around the process-wide table built on first use.
const std::vector<Vec3f>& blackbodyLut();

/// Planck spectral radiance at wavelength `lambdaMetres` for temperature `T`.
/// Only relative values are meaningful (used by the integrator and tests).
double planckRadiance(double lambdaMetres, double temperatureK);

/// CIE 1931 colour matching functions (Wyman, Sloan & Shirley 2013 fit).
Vec3d cie1931(double wavelengthNm);

/// Convert CIE XYZ to linear sRGB (Rec. 709 primaries, D65).
Vec3f xyzToSrgb(const Vec3d& xyz);

}  // namespace eh

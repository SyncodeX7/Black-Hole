#pragma once

#include "core/math.hpp"

namespace eh {

/// Narkowicz ACES filmic approximation, operating on scene-referred linear RGB.
inline Vec3f acesTonemap(const Vec3f& color) {
    const Vec3f x = max(color, Vec3f{0.0f, 0.0f, 0.0f});
    const Vec3f numerator = x * (x * 2.51f + 0.03f);
    const Vec3f denominator = x * (x * 2.43f + 0.59f) + 0.14f;
    const Vec3f mapped{numerator.x / denominator.x, numerator.y / denominator.y,
                       numerator.z / denominator.z};
    return min(max(mapped, Vec3f{0.0f, 0.0f, 0.0f}), Vec3f{1.0f, 1.0f, 1.0f});
}

/// IEC 61966-2-1 sRGB transfer function (linear -> encoded).
inline float linearToSrgb(float value) {
    const float v = clamp(value, 0.0f, 1.0f);
    return v <= 0.0031308f ? 12.92f * v : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
}

inline Vec3f linearToSrgb(const Vec3f& color) {
    return {linearToSrgb(color.x), linearToSrgb(color.y), linearToSrgb(color.z)};
}

inline uint8_t quantizeSrgb(float linear, float exposure) {
    const float encoded = linearToSrgb(linear * exposure);
    return static_cast<uint8_t>(clamp(encoded * 255.0f + 0.5f, 0.0f, 255.0f));
}

}  // namespace eh

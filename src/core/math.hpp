#pragma once

/// Small, dependency-free vector math used by both the CPU reference renderer
/// and the Vulkan backend's scene setup. Double precision is used for physics
/// tests; the real-time paths use float.

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace eh {

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kTwoPi = 2.0 * kPi;
inline constexpr double kDegToRad = kPi / 180.0;
inline constexpr double kRadToDeg = 180.0 / kPi;

/// Schwarzschild radius in units of the black-hole mass M (G = c = 1).
/// We use M as the unit of length throughout the renderer, so r_s = 2.
inline constexpr double kSchwarzschildRadius = 2.0;
/// Innermost stable circular orbit (6 M) and photon sphere (3 M).
inline constexpr double kIsco = 6.0;
inline constexpr double kPhotonSphere = 3.0;

template <typename T>
struct Vec3 {
    T x{}, y{}, z{};

    constexpr Vec3() = default;
    constexpr Vec3(T x_, T y_, T z_) : x(x_), y(y_), z(z_) {}
    explicit constexpr Vec3(T s) : x(s), y(s), z(s) {}

    constexpr T& operator[](int i) { return (&x)[i]; }
    constexpr const T& operator[](int i) const { return (&x)[i]; }
};

using Vec3f = Vec3<float>;
using Vec3d = Vec3<double>;

template <typename T>
constexpr Vec3<T> operator+(const Vec3<T>& a, const Vec3<T>& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
template <typename T>
constexpr Vec3<T> operator-(const Vec3<T>& a, const Vec3<T>& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
template <typename T>
constexpr Vec3<T> operator-(const Vec3<T>& a) {
    return {-a.x, -a.y, -a.z};
}
template <typename T>
constexpr Vec3<T> operator*(const Vec3<T>& a, T s) {
    return {a.x * s, a.y * s, a.z * s};
}
template <typename T>
constexpr Vec3<T> operator+(const Vec3<T>& a, T s) {
    return {a.x + s, a.y + s, a.z + s};
}
template <typename T>
constexpr Vec3<T> operator+(T s, const Vec3<T>& a) {
    return a + s;
}
template <typename T>
constexpr Vec3<T> operator-(const Vec3<T>& a, T s) {
    return {a.x - s, a.y - s, a.z - s};
}
template <typename T>
constexpr Vec3<T> operator*(T s, const Vec3<T>& a) {
    return a * s;
}
template <typename T>
constexpr Vec3<T> operator/(const Vec3<T>& a, T s) {
    return {a.x / s, a.y / s, a.z / s};
}
template <typename T>
constexpr Vec3<T> operator*(const Vec3<T>& a, const Vec3<T>& b) {
    return {a.x * b.x, a.y * b.y, a.z * b.z};
}
template <typename T>
constexpr Vec3<T>& operator+=(Vec3<T>& a, const Vec3<T>& b) {
    a.x += b.x;
    a.y += b.y;
    a.z += b.z;
    return a;
}
template <typename T>
constexpr Vec3<T>& operator-=(Vec3<T>& a, const Vec3<T>& b) {
    a.x -= b.x;
    a.y -= b.y;
    a.z -= b.z;
    return a;
}
template <typename T>
constexpr Vec3<T>& operator*=(Vec3<T>& a, T s) {
    a.x *= s;
    a.y *= s;
    a.z *= s;
    return a;
}

template <typename T>
constexpr T dot(const Vec3<T>& a, const Vec3<T>& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
template <typename T>
constexpr Vec3<T> cross(const Vec3<T>& a, const Vec3<T>& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
template <typename T>
inline T length(const Vec3<T>& a) {
    return std::sqrt(dot(a, a));
}
template <typename T>
inline Vec3<T> normalize(const Vec3<T>& a) {
    const T len = length(a);
    return len > T(0) ? a / len : Vec3<T>{T(0), T(0), T(1)};
}
template <typename T>
constexpr Vec3<T> abs(const Vec3<T>& a) {
    using std::abs;
    return {abs(a.x), abs(a.y), abs(a.z)};
}
template <typename T>
constexpr T maxComponent(const Vec3<T>& a) {
    return std::max(a.x, std::max(a.y, a.z));
}
template <typename T>
constexpr T minComponent(const Vec3<T>& a) {
    return std::min(a.x, std::min(a.y, a.z));
}
template <typename T>
constexpr Vec3<T> min(const Vec3<T>& a, const Vec3<T>& b) {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
}
template <typename T>
constexpr Vec3<T> max(const Vec3<T>& a, const Vec3<T>& b) {
    return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)};
}
template <typename T>
constexpr Vec3<T> mix(const Vec3<T>& a, const Vec3<T>& b, T t) {
    return a + (b - a) * t;
}
template <typename T>
constexpr T clamp(T v, T lo, T hi) {
    return std::min(std::max(v, lo), hi);
}
template <typename T>
constexpr T lerp(T a, T b, T t) {
    return a + (b - a) * t;
}

/// Convert a direction given in the local orthonormal frame of a static
/// observer at `pos` into Schwarzschild coordinate components.
///
/// The static observer's tetrad is
///   e_r = sqrt(1 - r_s/r) d/dr,  e_theta = (1/r) d/dtheta,
///   e_phi = (1/(r sin theta)) d/dphi.
/// In the Cartesian chart used for integration the angular basis vectors have
/// unit length, so only the radial component must be rescaled. The result is
/// NOT normalized: null geodesics are invariant under affine reparameterisation.
template <typename T>
inline Vec3<T> localToCoordinate(const Vec3<T>& localDir, const Vec3<T>& pos, T rs) {
    const T r = length(pos);
    if (r <= rs * T(1.0001)) {
        return localDir;
    }
    const Vec3<T> radial = pos / r;
    const T nr = dot(localDir, radial);
    const Vec3<T> tangential = localDir - radial * nr;
    const T lapse = std::sqrt(std::max(T(0), T(1) - rs / r));
    return radial * (nr * lapse) + tangential;
}

/// Inverse of localToCoordinate: express a coordinate direction in the
/// static observer's local frame.
template <typename T>
inline Vec3<T> coordinateToLocal(const Vec3<T>& coordDir, const Vec3<T>& pos, T rs) {
    const T r = length(pos);
    if (r <= rs * T(1.0001)) {
        return normalize(coordDir);
    }
    const Vec3<T> radial = pos / r;
    const T vr = dot(coordDir, radial);
    const Vec3<T> tangential = coordDir - radial * vr;
    const T lapse = std::sqrt(std::max(T(0), T(1) - rs / r));
    return normalize(radial * (vr / lapse) + tangential);
}

}  // namespace eh

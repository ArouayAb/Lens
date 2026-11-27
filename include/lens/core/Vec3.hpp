#pragma once

#include <cmath>
#include <cstddef>
#include <lens/core/MathUtils.hpp>
#include <lens/core/Vec2.hpp>

namespace Lens {

    // Three numbers: a position or direction in 3D, or an RGB colour. Same rules as Vec2: operators work
    // component by component; dot() and cross() are named functions.
    template<typename T>
    struct BasicVec3 {
        T x{};
        T y{};
        T z{};

        constexpr BasicVec3() = default;
        constexpr BasicVec3(T x_, T y_, T z_) : x(x_), y(y_), z(z_) {}
        constexpr explicit BasicVec3(T all) : x(all), y(all), z(all) {}
        constexpr BasicVec3(const BasicVec2<T>& xy, T z_) : x(xy.x), y(xy.y), z(z_) {}
        template<typename U>
        constexpr explicit BasicVec3(const BasicVec3<U>& o) : x(static_cast<T>(o.x)), y(static_cast<T>(o.y)), z(static_cast<T>(o.z)) {}

        [[nodiscard]] static constexpr BasicVec3 zero() { return {}; }
        [[nodiscard]] static constexpr BasicVec3 one() { return {T{1}, T{1}, T{1}}; }
        [[nodiscard]] static constexpr BasicVec3 unitX() { return {T{1}, T{0}, T{0}}; }
        [[nodiscard]] static constexpr BasicVec3 unitY() { return {T{0}, T{1}, T{0}}; }
        [[nodiscard]] static constexpr BasicVec3 unitZ() { return {T{0}, T{0}, T{1}}; }

        [[nodiscard]] constexpr BasicVec2<T> xy() const { return {x, y}; }

        [[nodiscard]] constexpr T& operator[](size_t index) { return index == 0 ? x : (index == 1 ? y : z); }
        [[nodiscard]] constexpr const T& operator[](size_t index) const { return index == 0 ? x : (index == 1 ? y : z); }

        constexpr BasicVec3 operator-() const { return {-x, -y, -z}; }
        constexpr BasicVec3& operator+=(const BasicVec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
        constexpr BasicVec3& operator-=(const BasicVec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
        constexpr BasicVec3& operator*=(const BasicVec3& o) { x *= o.x; y *= o.y; z *= o.z; return *this; }
        constexpr BasicVec3& operator/=(const BasicVec3& o) { x /= o.x; y /= o.y; z /= o.z; return *this; }
        constexpr BasicVec3& operator*=(T s) { x *= s; y *= s; z *= s; return *this; }
        constexpr BasicVec3& operator/=(T s) { x /= s; y /= s; z /= s; return *this; }

        friend constexpr BasicVec3 operator+(BasicVec3 a, const BasicVec3& b) { return a += b; }
        friend constexpr BasicVec3 operator-(BasicVec3 a, const BasicVec3& b) { return a -= b; }
        friend constexpr BasicVec3 operator*(BasicVec3 a, const BasicVec3& b) { return a *= b; }
        friend constexpr BasicVec3 operator/(BasicVec3 a, const BasicVec3& b) { return a /= b; }
        friend constexpr BasicVec3 operator*(BasicVec3 a, T s) { return a *= s; }
        friend constexpr BasicVec3 operator*(T s, BasicVec3 a) { return a *= s; }
        friend constexpr BasicVec3 operator/(BasicVec3 a, T s) { return a /= s; }
        friend constexpr bool operator==(const BasicVec3&, const BasicVec3&) = default;
    };

    using Vec3 = BasicVec3<float>;
    using Vec3i = BasicVec3<int>;

    template<typename T>
    [[nodiscard]] constexpr T dot(const BasicVec3<T>& a, const BasicVec3<T>& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

    // A vector perpendicular to both a and b (right-handed: x cross y = z).
    template<typename T>
    [[nodiscard]] constexpr BasicVec3<T> cross(const BasicVec3<T>& a, const BasicVec3<T>& b)
    {
        return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    }

    template<typename T>
    [[nodiscard]] constexpr T lengthSquared(const BasicVec3<T>& v) { return dot(v, v); }

    template<typename T>
    [[nodiscard]] T length(const BasicVec3<T>& v) { return std::sqrt(lengthSquared(v)); }

    template<typename T>
    [[nodiscard]] T distance(const BasicVec3<T>& a, const BasicVec3<T>& b) { return length(b - a); }

    template<typename T>
    [[nodiscard]] BasicVec3<T> normalize(const BasicVec3<T>& v)
    {
        const T len = length(v);
        return len > T{0} ? v / len : BasicVec3<T>{};
    }

    // The mirror image of v at a surface with the given (unit length) normal.
    template<typename T>
    [[nodiscard]] constexpr BasicVec3<T> reflect(const BasicVec3<T>& v, const BasicVec3<T>& normal)
    {
        return v - normal * (T{2} * dot(v, normal));
    }

    template<typename T>
    [[nodiscard]] constexpr BasicVec3<T> min(const BasicVec3<T>& a, const BasicVec3<T>& b)
    {
        return {a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, a.z < b.z ? a.z : b.z};
    }

    template<typename T>
    [[nodiscard]] constexpr BasicVec3<T> max(const BasicVec3<T>& a, const BasicVec3<T>& b)
    {
        return {a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y, a.z > b.z ? a.z : b.z};
    }

    template<typename T>
    [[nodiscard]] constexpr BasicVec3<T> clamp(const BasicVec3<T>& v, const BasicVec3<T>& low, const BasicVec3<T>& high)
    {
        return min(max(v, low), high);
    }

    [[nodiscard]] inline bool approxEqual(const Vec3& a, const Vec3& b, float tolerance = 1e-5f)
    {
        return approxEqual(a.x, b.x, tolerance) && approxEqual(a.y, b.y, tolerance) && approxEqual(a.z, b.z, tolerance);
    }

} // Lens

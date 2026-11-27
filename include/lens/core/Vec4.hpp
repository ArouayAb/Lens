#pragma once

#include <cmath>
#include <cstddef>
#include <lens/core/MathUtils.hpp>
#include <lens/core/Vec3.hpp>

namespace Lens {

    // Four numbers: a homogeneous position (x, y, z, w), or something that needs a fourth value such as a colour
    // with alpha. Same rules as Vec2 and Vec3.
    template<typename T>
    struct BasicVec4 {
        T x{};
        T y{};
        T z{};
        T w{};

        constexpr BasicVec4() = default;
        constexpr BasicVec4(T x_, T y_, T z_, T w_) : x(x_), y(y_), z(z_), w(w_) {}
        constexpr explicit BasicVec4(T all) : x(all), y(all), z(all), w(all) {}
        constexpr BasicVec4(const BasicVec3<T>& xyz, T w_) : x(xyz.x), y(xyz.y), z(xyz.z), w(w_) {}
        template<typename U>
        constexpr explicit BasicVec4(const BasicVec4<U>& o) :
            x(static_cast<T>(o.x)), y(static_cast<T>(o.y)), z(static_cast<T>(o.z)), w(static_cast<T>(o.w)) {}

        [[nodiscard]] static constexpr BasicVec4 zero() { return {}; }
        [[nodiscard]] constexpr BasicVec3<T> xyz() const { return {x, y, z}; }

        [[nodiscard]] constexpr T& operator[](size_t index)
        {
            return index == 0 ? x : (index == 1 ? y : (index == 2 ? z : w));
        }
        [[nodiscard]] constexpr const T& operator[](size_t index) const
        {
            return index == 0 ? x : (index == 1 ? y : (index == 2 ? z : w));
        }

        constexpr BasicVec4 operator-() const { return {-x, -y, -z, -w}; }
        constexpr BasicVec4& operator+=(const BasicVec4& o) { x += o.x; y += o.y; z += o.z; w += o.w; return *this; }
        constexpr BasicVec4& operator-=(const BasicVec4& o) { x -= o.x; y -= o.y; z -= o.z; w -= o.w; return *this; }
        constexpr BasicVec4& operator*=(const BasicVec4& o) { x *= o.x; y *= o.y; z *= o.z; w *= o.w; return *this; }
        constexpr BasicVec4& operator/=(const BasicVec4& o) { x /= o.x; y /= o.y; z /= o.z; w /= o.w; return *this; }
        constexpr BasicVec4& operator*=(T s) { x *= s; y *= s; z *= s; w *= s; return *this; }
        constexpr BasicVec4& operator/=(T s) { x /= s; y /= s; z /= s; w /= s; return *this; }

        friend constexpr BasicVec4 operator+(BasicVec4 a, const BasicVec4& b) { return a += b; }
        friend constexpr BasicVec4 operator-(BasicVec4 a, const BasicVec4& b) { return a -= b; }
        friend constexpr BasicVec4 operator*(BasicVec4 a, const BasicVec4& b) { return a *= b; }
        friend constexpr BasicVec4 operator/(BasicVec4 a, const BasicVec4& b) { return a /= b; }
        friend constexpr BasicVec4 operator*(BasicVec4 a, T s) { return a *= s; }
        friend constexpr BasicVec4 operator*(T s, BasicVec4 a) { return a *= s; }
        friend constexpr BasicVec4 operator/(BasicVec4 a, T s) { return a /= s; }
        friend constexpr bool operator==(const BasicVec4&, const BasicVec4&) = default;
    };

    using Vec4 = BasicVec4<float>;
    using Vec4i = BasicVec4<int>;

    template<typename T>
    [[nodiscard]] constexpr T dot(const BasicVec4<T>& a, const BasicVec4<T>& b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }

    template<typename T>
    [[nodiscard]] constexpr T lengthSquared(const BasicVec4<T>& v) { return dot(v, v); }

    template<typename T>
    [[nodiscard]] T length(const BasicVec4<T>& v) { return std::sqrt(lengthSquared(v)); }

    template<typename T>
    [[nodiscard]] BasicVec4<T> normalize(const BasicVec4<T>& v)
    {
        const T len = length(v);
        return len > T{0} ? v / len : BasicVec4<T>{};
    }

    [[nodiscard]] inline bool approxEqual(const Vec4& a, const Vec4& b, float tolerance = 1e-5f)
    {
        return approxEqual(a.x, b.x, tolerance) && approxEqual(a.y, b.y, tolerance) &&
               approxEqual(a.z, b.z, tolerance) && approxEqual(a.w, b.w, tolerance);
    }

} // Lens

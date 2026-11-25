#pragma once

#include <cmath>
#include <cstddef>
#include <lens/core/MathUtils.hpp>

namespace Lens {

    // A pair of numbers: a position, a direction, a size in pixels, a texture coordinate...
    // Operators work component by component, so Vec2{1, 2} * Vec2{3, 4} is {3, 8}. For the dot product
    // use dot(a, b). `Vec2` is the float version, `Vec2i` the integer one (pixel positions, window sizes).
    template<typename T>
    struct BasicVec2 {
        T x{};
        T y{};

        constexpr BasicVec2() = default;
        constexpr BasicVec2(T x_, T y_) : x(x_), y(y_) {}
        constexpr explicit BasicVec2(T both) : x(both), y(both) {}
        template<typename U>
        constexpr explicit BasicVec2(const BasicVec2<U>& other) : x(static_cast<T>(other.x)), y(static_cast<T>(other.y)) {}

        [[nodiscard]] static constexpr BasicVec2 zero() { return {}; }
        [[nodiscard]] static constexpr BasicVec2 one() { return {T{1}, T{1}}; }
        [[nodiscard]] static constexpr BasicVec2 unitX() { return {T{1}, T{0}}; }
        [[nodiscard]] static constexpr BasicVec2 unitY() { return {T{0}, T{1}}; }

        [[nodiscard]] constexpr T& operator[](size_t index) { return index == 0 ? x : y; }
        [[nodiscard]] constexpr const T& operator[](size_t index) const { return index == 0 ? x : y; }

        constexpr BasicVec2 operator-() const { return {-x, -y}; }
        constexpr BasicVec2& operator+=(const BasicVec2& o) { x += o.x; y += o.y; return *this; }
        constexpr BasicVec2& operator-=(const BasicVec2& o) { x -= o.x; y -= o.y; return *this; }
        constexpr BasicVec2& operator*=(const BasicVec2& o) { x *= o.x; y *= o.y; return *this; }
        constexpr BasicVec2& operator/=(const BasicVec2& o) { x /= o.x; y /= o.y; return *this; }
        constexpr BasicVec2& operator*=(T s) { x *= s; y *= s; return *this; }
        constexpr BasicVec2& operator/=(T s) { x /= s; y /= s; return *this; }

        friend constexpr BasicVec2 operator+(BasicVec2 a, const BasicVec2& b) { return a += b; }
        friend constexpr BasicVec2 operator-(BasicVec2 a, const BasicVec2& b) { return a -= b; }
        friend constexpr BasicVec2 operator*(BasicVec2 a, const BasicVec2& b) { return a *= b; }
        friend constexpr BasicVec2 operator/(BasicVec2 a, const BasicVec2& b) { return a /= b; }
        friend constexpr BasicVec2 operator*(BasicVec2 a, T s) { return a *= s; }
        friend constexpr BasicVec2 operator*(T s, BasicVec2 a) { return a *= s; }
        friend constexpr BasicVec2 operator/(BasicVec2 a, T s) { return a /= s; }
        friend constexpr bool operator==(const BasicVec2&, const BasicVec2&) = default;
    };

    using Vec2 = BasicVec2<float>;
    using Vec2i = BasicVec2<int>;

    // A "point" is a Vec2 used as a position. There is no separate Point type: most engines do the same, and a
    // second type would only add conversions.
    using Point = Vec2;
    using PointI = Vec2i;

    template<typename T>
    [[nodiscard]] constexpr T dot(const BasicVec2<T>& a, const BasicVec2<T>& b) { return a.x * b.x + a.y * b.y; }

    // The z component of the 3D cross product: positive when b is counter-clockwise from a.
    template<typename T>
    [[nodiscard]] constexpr T cross(const BasicVec2<T>& a, const BasicVec2<T>& b) { return a.x * b.y - a.y * b.x; }

    template<typename T>
    [[nodiscard]] constexpr T lengthSquared(const BasicVec2<T>& v) { return dot(v, v); }

    template<typename T>
    [[nodiscard]] T length(const BasicVec2<T>& v) { return std::sqrt(lengthSquared(v)); }

    template<typename T>
    [[nodiscard]] T distance(const BasicVec2<T>& a, const BasicVec2<T>& b) { return length(b - a); }

    // The same direction with length 1. The zero vector has no direction and stays zero.
    template<typename T>
    [[nodiscard]] BasicVec2<T> normalize(const BasicVec2<T>& v)
    {
        const T len = length(v);
        return len > T{0} ? v / len : BasicVec2<T>{};
    }

    // The vector turned 90 degrees counter-clockwise.
    template<typename T>
    [[nodiscard]] constexpr BasicVec2<T> perpendicular(const BasicVec2<T>& v) { return {-v.y, v.x}; }

    template<typename T>
    [[nodiscard]] constexpr BasicVec2<T> min(const BasicVec2<T>& a, const BasicVec2<T>& b)
    {
        return {a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y};
    }

    template<typename T>
    [[nodiscard]] constexpr BasicVec2<T> max(const BasicVec2<T>& a, const BasicVec2<T>& b)
    {
        return {a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y};
    }

    template<typename T>
    [[nodiscard]] constexpr BasicVec2<T> clamp(const BasicVec2<T>& v, const BasicVec2<T>& low, const BasicVec2<T>& high)
    {
        return min(max(v, low), high);
    }

    [[nodiscard]] inline bool approxEqual(const Vec2& a, const Vec2& b, float tolerance = 1e-5f)
    {
        return approxEqual(a.x, b.x, tolerance) && approxEqual(a.y, b.y, tolerance);
    }

} // Lens

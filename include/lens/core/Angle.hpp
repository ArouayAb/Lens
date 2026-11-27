#pragma once

#include <cmath>
#include <compare>

namespace Lens {

    inline constexpr float pi = 3.14159265358979323846f;

    // An angle that knows its unit. Passing a bare float around invites mixing up degrees and radians;
    // an Angle can only be made with an explicit unit and converts to either.
    //
    //     Angle quarter = Angle::degrees(90);
    //     float r = quarter.radians();   // 1.5708
    class Angle {
    public:
        constexpr Angle() = default; // zero

        [[nodiscard]] static constexpr Angle radians(float value) { return Angle(value); }
        [[nodiscard]] static constexpr Angle degrees(float value) { return Angle(value * (pi / 180.0f)); }

        [[nodiscard]] constexpr float radians() const { return radians_; }
        [[nodiscard]] constexpr float degrees() const { return radians_ * (180.0f / pi); }

        constexpr Angle operator-() const { return Angle(-radians_); }
        constexpr Angle& operator+=(Angle other) { radians_ += other.radians_; return *this; }
        constexpr Angle& operator-=(Angle other) { radians_ -= other.radians_; return *this; }
        constexpr Angle& operator*=(float scale) { radians_ *= scale; return *this; }
        constexpr Angle& operator/=(float scale) { radians_ /= scale; return *this; }

        friend constexpr Angle operator+(Angle a, Angle b) { return a += b; }
        friend constexpr Angle operator-(Angle a, Angle b) { return a -= b; }
        friend constexpr Angle operator*(Angle a, float scale) { return a *= scale; }
        friend constexpr Angle operator*(float scale, Angle a) { return a *= scale; }
        friend constexpr Angle operator/(Angle a, float scale) { return a /= scale; }
        friend constexpr float operator/(Angle a, Angle b) { return a.radians_ / b.radians_; } // a ratio, no unit
        friend constexpr auto operator<=>(const Angle&, const Angle&) = default;

    private:
        explicit constexpr Angle(float radians) : radians_(radians) {}
        float radians_{0.0f};
    };

    [[nodiscard]] inline float sin(Angle a) { return std::sin(a.radians()); }
    [[nodiscard]] inline float cos(Angle a) { return std::cos(a.radians()); }
    [[nodiscard]] inline float tan(Angle a) { return std::tan(a.radians()); }

} // Lens

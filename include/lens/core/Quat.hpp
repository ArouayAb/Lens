#pragma once

#include <algorithm>
#include <cmath>
#include <lens/core/Angle.hpp>
#include <lens/core/Vec3.hpp>

namespace Lens {

    // Three rotation angles, one around each axis.
    struct EulerAngles {
        Angle x; // pitch: around the X axis
        Angle y; // yaw: around the Y axis
        Angle z; // roll: around the Z axis
    };

    // A rotation in 3D, stored as four numbers (w, x, y, z).
    //
    // Why not three angles? Angles suffer from "gimbal lock", are awkward to combine and to blend smoothly. A
    // quaternion has none of those problems: multiplying two quaternions combines their rotations (the right one
    // is applied first), and multiplying a quaternion with a Vec3 rotates the vector.
    //
    //     Quat turn = Quat::angleAxis(Angle::degrees(90), Vec3::unitY());   // 90 degrees around Y
    //     Vec3 forward = turn * Vec3{0, 0, -1};                              // now pointing to -X
    //
    // The numbers only describe a rotation while the quaternion has length 1; the functions here keep it that way.
    struct Quat {
        float w{1.0f};
        float x{0.0f};
        float y{0.0f};
        float z{0.0f};

        constexpr Quat() = default; // no rotation
        constexpr Quat(float w_, float x_, float y_, float z_) : w(w_), x(x_), y(y_), z(z_) {}

        [[nodiscard]] static constexpr Quat identity() { return {}; }

        // Turn by `angle` around `axis` (counter-clockwise looking down the axis towards the origin).
        [[nodiscard]] static Quat angleAxis(Angle angle, const Vec3& axis)
        {
            const Vec3 unit = normalize(axis);
            const float half = angle.radians() * 0.5f;
            const float s = std::sin(half);
            return {std::cos(half), unit.x * s, unit.y * s, unit.z * s};
        }

        // Turn around X, then around Y, then around Z (all about the fixed world axes).
        [[nodiscard]] static Quat fromEuler(Angle ax, Angle ay, Angle az)
        {
            const float cx = std::cos(ax.radians() * 0.5f), sx = std::sin(ax.radians() * 0.5f);
            const float cy = std::cos(ay.radians() * 0.5f), sy = std::sin(ay.radians() * 0.5f);
            const float cz = std::cos(az.radians() * 0.5f), sz = std::sin(az.radians() * 0.5f);
            return {cx * cy * cz + sx * sy * sz, sx * cy * cz - cx * sy * sz, cx * sy * cz + sx * cy * sz, cx * cy * sz - sx * sy * cz};
        }

        // The rotation whose axes are the three given directions: where X, Y and Z end up. They must be
        // perpendicular and of length 1.
        [[nodiscard]] static Quat fromAxes(const Vec3& xAxis, const Vec3& yAxis, const Vec3& zAxis)
        {
            // Entries of the rotation matrix whose columns are the three axes.
            const float m00 = xAxis.x, m10 = xAxis.y, m20 = xAxis.z;
            const float m01 = yAxis.x, m11 = yAxis.y, m21 = yAxis.z;
            const float m02 = zAxis.x, m12 = zAxis.y, m22 = zAxis.z;

            // Pick the numerically safest of four equivalent formulas (avoids dividing by a tiny number).
            const float trace = m00 + m11 + m22;
            Quat q;
            if (trace > 0.0f) {
                const float s = std::sqrt(trace + 1.0f) * 2.0f;
                q = {0.25f * s, (m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s};
            } else if (m00 > m11 && m00 > m22) {
                const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
                q = {(m21 - m12) / s, 0.25f * s, (m01 + m10) / s, (m02 + m20) / s};
            } else if (m11 > m22) {
                const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
                q = {(m02 - m20) / s, (m01 + m10) / s, 0.25f * s, (m12 + m21) / s};
            } else {
                const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
                q = {(m10 - m01) / s, (m02 + m20) / s, (m12 + m21) / s, 0.25f * s};
            }
            return q;
        }

        // The rotation that makes -Z (a camera's forward) point along `forward`, with `up` as the rough up direction.
        [[nodiscard]] static Quat lookRotation(const Vec3& forward, const Vec3& up = Vec3::unitY())
        {
            const Vec3 back = normalize(-forward);
            const Vec3 right = normalize(cross(up, back));
            const Vec3 trueUp = cross(back, right);
            return fromAxes(right, trueUp, back);
        }

        [[nodiscard]] constexpr Quat conjugate() const { return {w, -x, -y, -z}; }
        [[nodiscard]] constexpr float lengthSquared() const { return w * w + x * x + y * y + z * z; }
        [[nodiscard]] float length() const { return std::sqrt(lengthSquared()); }

        // The rotation that undoes this one.
        [[nodiscard]] constexpr Quat inverse() const
        {
            const float n = lengthSquared();
            return {w / n, -x / n, -y / n, -z / n};
        }

        // Length 1 again, after many multiplications have let rounding errors accumulate.
        [[nodiscard]] Quat normalized() const
        {
            const float len = length();
            return len > 0.0f ? Quat{w / len, x / len, y / len, z / len} : Quat{};
        }

        [[nodiscard]] EulerAngles toEuler() const
        {
            const float pitch = std::atan2(2.0f * (y * z + w * x), w * w - x * x - y * y + z * z);
            const float yaw = std::asin(std::clamp(-2.0f * (x * z - w * y), -1.0f, 1.0f));
            const float roll = std::atan2(2.0f * (x * y + w * z), w * w + x * x - y * y - z * z);
            return {Angle::radians(pitch), Angle::radians(yaw), Angle::radians(roll)};
        }

        friend constexpr bool operator==(const Quat&, const Quat&) = default;
    };

    // Combines two rotations: `a * b` turns by b first, then by a.
    [[nodiscard]] constexpr Quat operator*(const Quat& a, const Quat& b)
    {
        return {a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z,
                a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
                a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
    }

    // Rotates a vector.
    [[nodiscard]] constexpr Vec3 operator*(const Quat& q, const Vec3& v)
    {
        const Vec3 axis{q.x, q.y, q.z};
        const Vec3 t = cross(axis, v) * 2.0f;
        return v + t * q.w + cross(axis, t);
    }

    [[nodiscard]] constexpr float dot(const Quat& a, const Quat& b) { return a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z; }

    // Blends from a to b along the shortest arc at constant angular speed: t = 0 is a, t = 1 is b.
    [[nodiscard]] inline Quat slerp(const Quat& a, const Quat& b, float t)
    {
        Quat end = b;
        float cosTheta = dot(a, b);
        if (cosTheta < 0.0f) { // q and -q are the same rotation; go the short way round
            end = {-b.w, -b.x, -b.y, -b.z};
            cosTheta = -cosTheta;
        }
        if (cosTheta > 1.0f - 1e-6f) { // nearly the same rotation: sin(theta) would be ~0, use a straight blend
            return Quat{a.w + (end.w - a.w) * t, a.x + (end.x - a.x) * t, a.y + (end.y - a.y) * t, a.z + (end.z - a.z) * t}.normalized();
        }
        const float theta = std::acos(cosTheta);
        const float scaleA = std::sin((1.0f - t) * theta) / std::sin(theta);
        const float scaleB = std::sin(t * theta) / std::sin(theta);
        return {a.w * scaleA + end.w * scaleB, a.x * scaleA + end.x * scaleB, a.y * scaleA + end.y * scaleB, a.z * scaleA + end.z * scaleB};
    }

    [[nodiscard]] inline bool approxEqual(const Quat& a, const Quat& b, float tolerance = 1e-5f)
    {
        // q and -q are the same rotation.
        const bool same = approxEqual(a.w, b.w, tolerance) && approxEqual(a.x, b.x, tolerance) && approxEqual(a.y, b.y, tolerance) && approxEqual(a.z, b.z, tolerance);
        const bool opposite = approxEqual(a.w, -b.w, tolerance) && approxEqual(a.x, -b.x, tolerance) && approxEqual(a.y, -b.y, tolerance) && approxEqual(a.z, -b.z, tolerance);
        return same || opposite;
    }

} // Lens

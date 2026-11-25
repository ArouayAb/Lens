#pragma once

#include <array>
#include <cmath>
#include <lens/core/Angle.hpp>
#include <lens/core/Quat.hpp>
#include <lens/core/Vec3.hpp>
#include <lens/core/Vec4.hpp>

namespace Lens {

    // A 4x4 matrix: the standard way to combine moving, turning and scaling (and a camera's view and projection)
    // into one object that can be applied to many points.
    //
    // Memory layout is column-major, the layout GPUs expect: m[column][row], and data() can be uploaded as it is.
    //
    //     Mat4 model = Mat4::translation({0, 1, 0}) * Mat4::rotation(turn) * Mat4::scaling(Vec3{2});
    //     Vec3 world = model.transformPoint(localPoint);
    //
    // In a product `a * b`, b is applied first. So the example above scales first, then rotates, then moves.
    //
    // Conventions: right-handed coordinates, Y up, the camera looks down -Z. Projection matrices map depth to the
    // range 0..1 (what Vulkan, Metal and Direct3D use).
    struct Mat4 {
        std::array<Vec4, 4> columns{Vec4{1, 0, 0, 0}, Vec4{0, 1, 0, 0}, Vec4{0, 0, 1, 0}, Vec4{0, 0, 0, 1}}; // identity

        constexpr Mat4() = default;
        constexpr Mat4(const Vec4& c0, const Vec4& c1, const Vec4& c2, const Vec4& c3) : columns{c0, c1, c2, c3} {}

        [[nodiscard]] static constexpr Mat4 identity() { return {}; }

        // Reads 16 floats in column-major order (for instance from a glTF file).
        [[nodiscard]] static Mat4 fromArray(const float* values)
        {
            return {Vec4{values[0], values[1], values[2], values[3]}, Vec4{values[4], values[5], values[6], values[7]},
                    Vec4{values[8], values[9], values[10], values[11]}, Vec4{values[12], values[13], values[14], values[15]}};
        }

        [[nodiscard]] static constexpr Mat4 translation(const Vec3& offset)
        {
            Mat4 m;
            m.columns[3] = {offset.x, offset.y, offset.z, 1.0f};
            return m;
        }

        [[nodiscard]] static constexpr Mat4 scaling(const Vec3& factors)
        {
            Mat4 m;
            m.columns[0].x = factors.x;
            m.columns[1].y = factors.y;
            m.columns[2].z = factors.z;
            return m;
        }

        [[nodiscard]] static constexpr Mat4 rotation(const Quat& q)
        {
            const float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
            const float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
            const float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
            return {Vec4{1.0f - 2.0f * (yy + zz), 2.0f * (xy + wz), 2.0f * (xz - wy), 0.0f},
                    Vec4{2.0f * (xy - wz), 1.0f - 2.0f * (xx + zz), 2.0f * (yz + wx), 0.0f},
                    Vec4{2.0f * (xz + wy), 2.0f * (yz - wx), 1.0f - 2.0f * (xx + yy), 0.0f},
                    Vec4{0.0f, 0.0f, 0.0f, 1.0f}};
        }

        // A camera at `eye` looking at `target`: moves the world so the camera ends up at the origin looking down -Z.
        [[nodiscard]] static Mat4 lookAt(const Vec3& eye, const Vec3& target, const Vec3& up)
        {
            const Vec3 forward = normalize(target - eye);
            const Vec3 side = normalize(cross(forward, up));
            const Vec3 trueUp = cross(side, forward);
            return {Vec4{side.x, trueUp.x, -forward.x, 0.0f}, Vec4{side.y, trueUp.y, -forward.y, 0.0f},
                    Vec4{side.z, trueUp.z, -forward.z, 0.0f},
                    Vec4{-dot(side, eye), -dot(trueUp, eye), dot(forward, eye), 1.0f}};
        }

        // Perspective projection: things further away look smaller. `fovY` is the full vertical opening angle,
        // `aspect` is width / height. Depth between `nearPlane` and `farPlane` maps to 0..1.
        [[nodiscard]] static Mat4 perspective(Angle fovY, float aspect, float nearPlane, float farPlane)
        {
            const float tanHalf = std::tan(fovY.radians() * 0.5f);
            Mat4 m;
            m.columns = {Vec4{1.0f / (aspect * tanHalf), 0, 0, 0}, Vec4{0, 1.0f / tanHalf, 0, 0},
                         Vec4{0, 0, farPlane / (nearPlane - farPlane), -1.0f},
                         Vec4{0, 0, -(farPlane * nearPlane) / (farPlane - nearPlane), 0}};
            return m;
        }

        // Orthographic projection: no perspective, sizes do not depend on distance (2D games, shadow maps).
        [[nodiscard]] static Mat4 orthographic(float left, float right, float bottom, float top, float nearPlane, float farPlane)
        {
            Mat4 m;
            m.columns = {Vec4{2.0f / (right - left), 0, 0, 0}, Vec4{0, 2.0f / (top - bottom), 0, 0},
                         Vec4{0, 0, -1.0f / (farPlane - nearPlane), 0},
                         Vec4{-(right + left) / (right - left), -(top + bottom) / (top - bottom), -nearPlane / (farPlane - nearPlane), 1.0f}};
            return m;
        }

        [[nodiscard]] constexpr Vec4& operator[](size_t column) { return columns[column]; }
        [[nodiscard]] constexpr const Vec4& operator[](size_t column) const { return columns[column]; }

        // 16 floats, column-major, ready to be copied to the GPU.
        [[nodiscard]] const float* data() const { return &columns[0].x; }

        [[nodiscard]] constexpr Mat4 transposed() const
        {
            Mat4 t;
            for (size_t c = 0; c < 4; ++c) {
                for (size_t r = 0; r < 4; ++r) {
                    t.columns[c][r] = columns[r][c];
                }
            }
            return t;
        }

        // Applies the matrix to a position (the translation counts) or to a direction (it does not).
        [[nodiscard]] constexpr Vec3 transformPoint(const Vec3& p) const
        {
            return {columns[0].x * p.x + columns[1].x * p.y + columns[2].x * p.z + columns[3].x,
                    columns[0].y * p.x + columns[1].y * p.y + columns[2].y * p.z + columns[3].y,
                    columns[0].z * p.x + columns[1].z * p.y + columns[2].z * p.z + columns[3].z};
        }
        [[nodiscard]] constexpr Vec3 transformDirection(const Vec3& d) const
        {
            return {columns[0].x * d.x + columns[1].x * d.y + columns[2].x * d.z,
                    columns[0].y * d.x + columns[1].y * d.y + columns[2].y * d.z,
                    columns[0].z * d.x + columns[1].z * d.y + columns[2].z * d.z};
        }

        // The rotation part, assuming the matrix has no scale and no skew.
        [[nodiscard]] Quat toQuat() const
        {
            return Quat::fromAxes(columns[0].xyz(), columns[1].xyz(), columns[2].xyz());
        }

        // The matrix that undoes this one. Only valid if determinant() is not 0.
        [[nodiscard]] Mat4 inverse() const;
        [[nodiscard]] float determinant() const;

        friend constexpr bool operator==(const Mat4&, const Mat4&) = default;
    };

    static_assert(sizeof(Mat4) == 16 * sizeof(float), "Mat4 must be exactly 16 floats so it can be sent to the GPU");

    [[nodiscard]] constexpr Vec4 operator*(const Mat4& m, const Vec4& v)
    {
        return m.columns[0] * v.x + m.columns[1] * v.y + m.columns[2] * v.z + m.columns[3] * v.w;
    }

    [[nodiscard]] constexpr Mat4 operator*(const Mat4& a, const Mat4& b)
    {
        return {a * b.columns[0], a * b.columns[1], a * b.columns[2], a * b.columns[3]};
    }

    [[nodiscard]] inline bool approxEqual(const Mat4& a, const Mat4& b, float tolerance = 1e-5f)
    {
        for (size_t c = 0; c < 4; ++c) {
            if (!approxEqual(a[c], b[c], tolerance)) return false;
        }
        return true;
    }

    // --- Inverse and determinant ---------------------------------------------------------------------
    // The cofactor expansion, written out. It treats the 16 numbers as a matrix and returns the inverse in the
    // same layout, so it does not care that ours is column-major.

    inline float Mat4::determinant() const
    {
        const float* m = data();
        const float s0 = m[0] * m[5] - m[4] * m[1];
        const float s1 = m[0] * m[9] - m[8] * m[1];
        const float s2 = m[0] * m[13] - m[12] * m[1];
        const float s3 = m[4] * m[9] - m[8] * m[5];
        const float s4 = m[4] * m[13] - m[12] * m[5];
        const float s5 = m[8] * m[13] - m[12] * m[9];
        const float c5 = m[10] * m[15] - m[14] * m[11];
        const float c4 = m[6] * m[15] - m[14] * m[7];
        const float c3 = m[6] * m[11] - m[10] * m[7];
        const float c2 = m[2] * m[15] - m[14] * m[3];
        const float c1 = m[2] * m[11] - m[10] * m[3];
        const float c0 = m[2] * m[7] - m[6] * m[3];
        return s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;
    }

    inline Mat4 Mat4::inverse() const
    {
        const float* m = data();
        const float s0 = m[0] * m[5] - m[4] * m[1];
        const float s1 = m[0] * m[9] - m[8] * m[1];
        const float s2 = m[0] * m[13] - m[12] * m[1];
        const float s3 = m[4] * m[9] - m[8] * m[5];
        const float s4 = m[4] * m[13] - m[12] * m[5];
        const float s5 = m[8] * m[13] - m[12] * m[9];
        const float c5 = m[10] * m[15] - m[14] * m[11];
        const float c4 = m[6] * m[15] - m[14] * m[7];
        const float c3 = m[6] * m[11] - m[10] * m[7];
        const float c2 = m[2] * m[15] - m[14] * m[3];
        const float c1 = m[2] * m[11] - m[10] * m[3];
        const float c0 = m[2] * m[7] - m[6] * m[3];
        const float inverseDeterminant = 1.0f / (s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0);

        float r[16];
        r[0] = (m[5] * c5 - m[9] * c4 + m[13] * c3) * inverseDeterminant;
        r[1] = (-m[1] * c5 + m[9] * c2 - m[13] * c1) * inverseDeterminant;
        r[2] = (m[1] * c4 - m[5] * c2 + m[13] * c0) * inverseDeterminant;
        r[3] = (-m[1] * c3 + m[5] * c1 - m[9] * c0) * inverseDeterminant;
        r[4] = (-m[4] * c5 + m[8] * c4 - m[12] * c3) * inverseDeterminant;
        r[5] = (m[0] * c5 - m[8] * c2 + m[12] * c1) * inverseDeterminant;
        r[6] = (-m[0] * c4 + m[4] * c2 - m[12] * c0) * inverseDeterminant;
        r[7] = (m[0] * c3 - m[4] * c1 + m[8] * c0) * inverseDeterminant;
        r[8] = (m[7] * s5 - m[11] * s4 + m[15] * s3) * inverseDeterminant;
        r[9] = (-m[3] * s5 + m[11] * s2 - m[15] * s1) * inverseDeterminant;
        r[10] = (m[3] * s4 - m[7] * s2 + m[15] * s0) * inverseDeterminant;
        r[11] = (-m[3] * s3 + m[7] * s1 - m[11] * s0) * inverseDeterminant;
        r[12] = (-m[6] * s5 + m[10] * s4 - m[14] * s3) * inverseDeterminant;
        r[13] = (m[2] * s5 - m[10] * s2 + m[14] * s1) * inverseDeterminant;
        r[14] = (-m[2] * s4 + m[6] * s2 - m[14] * s0) * inverseDeterminant;
        r[15] = (m[2] * s3 - m[6] * s1 + m[10] * s0) * inverseDeterminant;
        return fromArray(r);
    }

} // Lens

#include "engine/geometry/Frustum.hpp"

namespace Lens::Internal {

    Frustum::Frustum(const Mat4& worldToClip)
    {
        // A point is inside the volume when -w <= x <= w, -w <= y <= w and 0 <= z <= w in clip space. Each of these is a plane in the world, made of the rows of the matrix: x, y, z and w of
        // a point are the dot products of its rows with the point, so w + x >= 0 is (row 3 + row 0) . p >= 0, and so on. (The matrix is stored by columns: m[column][row].)
        const auto row = [&](int index) {
            const auto r = static_cast<size_t>(index);
            return Vec4{worldToClip[0][r], worldToClip[1][r], worldToClip[2][r], worldToClip[3][r]};
        };
        const Vec4 x = row(0), y = row(1), z = row(2), w = row(3);
        const auto plane = [](const Vec4& v) { return Plane{{v.x, v.y, v.z}, v.w}; };
        planes_ = {plane(w + x), plane(w - x), plane(w + y), plane(w - y), plane(z), plane(w - z)};

        // The corners are where the corners of clip space (x and y from -1 to 1, depth 0 and 1) come from in the world.
        const Mat4 clipToWorld = worldToClip.inverse();
        size_t index = 0;
        for (const float depth : {0.0f, 1.0f}) {
            for (const float yy : {-1.0f, 1.0f}) {
                for (const float xx : {-1.0f, 1.0f}) {
                    const Vec4 point = clipToWorld * Vec4{xx, yy, depth, 1.0f};
                    corners_[index++] = point.xyz() / point.w;
                }
            }
        }
    }

    bool Frustum::intersects(const Bounds& box) const
    {
        for (const Plane& plane : planes_) {
            // The corner of the box that is farthest towards the inside of this plane: if even that is outside, the whole box is.
            const float x = plane.normal.x >= 0.0f ? box.max.x : box.min.x;
            const float y = plane.normal.y >= 0.0f ? box.max.y : box.min.y;
            const float z = plane.normal.z >= 0.0f ? box.max.z : box.min.z;
            if (plane.normal.x * x + plane.normal.y * y + plane.normal.z * z + plane.distance < 0.0f) return false; // false for a number that is not a number: it stays inside
        }
        return true;
    }

} // Lens::Internal

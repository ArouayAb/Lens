#include "engine/zoom/WorldMath.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Lens::Internal {

    WorldBox transformedBox(const WorldBox& box, const Mat4& matrix)
    {
        constexpr float big = std::numeric_limits<float>::max();
        WorldBox result{{big, big, big}, {-big, -big, -big}};
        for (int corner = 0; corner < 8; ++corner) {
            const Vec3 local{(corner & 1) ? box.max.x : box.min.x, (corner & 2) ? box.max.y : box.min.y, (corner & 4) ? box.max.z : box.min.z};
            const Vec4 moved = matrix * Vec4{local.x, local.y, local.z, 1.0f};
            result.min = {std::min(result.min.x, moved.x), std::min(result.min.y, moved.y), std::min(result.min.z, moved.z)};
            result.max = {std::max(result.max.x, moved.x), std::max(result.max.y, moved.y), std::max(result.max.z, moved.z)};
        }
        return result;
    }

    float distanceToBox(const Vec3& point, const WorldBox& box)
    {
        const float dx = std::max({box.min.x - point.x, 0.0f, point.x - box.max.x});
        const float dy = std::max({box.min.y - point.y, 0.0f, point.y - box.max.y});
        const float dz = std::max({box.min.z - point.z, 0.0f, point.z - box.max.z});
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    }

    bool boxesTouch(const WorldBox& a, const WorldBox& b)
    {
        return a.min.x <= b.max.x && a.max.x >= b.min.x && a.min.y <= b.max.y && a.max.y >= b.min.y && a.min.z <= b.max.z && a.max.z >= b.min.z;
    }

    std::optional<float> rayHitsBox(const Vec3& origin, const Vec3& direction, const WorldBox& box)
    {
        float nearest = 0.0f;
        float farthest = std::numeric_limits<float>::max();
        const float o[3] = {origin.x, origin.y, origin.z};
        const float d[3] = {direction.x, direction.y, direction.z};
        const float low[3] = {box.min.x, box.min.y, box.min.z};
        const float high[3] = {box.max.x, box.max.y, box.max.z};
        for (int axis = 0; axis < 3; ++axis) {
            if (d[axis] == 0.0f) {
                if (o[axis] < low[axis] || o[axis] > high[axis]) return std::nullopt; // parallel to the slab and outside it
                continue;
            }
            float entry = (low[axis] - o[axis]) / d[axis];
            float exit = (high[axis] - o[axis]) / d[axis];
            if (entry > exit) std::swap(entry, exit);
            nearest = std::max(nearest, entry);
            farthest = std::min(farthest, exit);
            if (nearest > farthest) return std::nullopt;
        }
        return nearest;
    }

} // Lens::Internal

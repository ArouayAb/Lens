#include "CameraCheck.hpp"

#include <algorithm>
#include <cmath>

namespace Bench {

    namespace {

        // The distance from a point to a box (0 inside it).
        float distanceToBox(const Lens::Vec3& p, const SolidBox& b)
        {
            const float dx = std::max({b.min.x - p.x, 0.0f, p.x - b.max.x});
            const float dy = std::max({b.min.y - p.y, 0.0f, p.y - b.max.y});
            const float dz = std::max({b.min.z - p.z, 0.0f, p.z - b.max.z});
            return std::sqrt(dx * dx + dy * dy + dz * dz);
        }

    } // namespace

    bool segmentMeetsBox(const Lens::Vec3& from, const Lens::Vec3& direction, float length, const SolidBox& box)
    {
        float near = 0.0f;
        float far = length;
        const float o[3] = {from.x, from.y, from.z};
        const float d[3] = {direction.x, direction.y, direction.z};
        const float lo[3] = {box.min.x, box.min.y, box.min.z};
        const float hi[3] = {box.max.x, box.max.y, box.max.z};
        for (int axis = 0; axis < 3; ++axis) {
            if (std::fabs(d[axis]) < 1e-9f) {
                if (o[axis] < lo[axis] || o[axis] > hi[axis]) return false; // parallel and outside the slab
                continue;
            }
            float t0 = (lo[axis] - o[axis]) / d[axis];
            float t1 = (hi[axis] - o[axis]) / d[axis];
            if (t0 > t1) std::swap(t0, t1);
            near = std::max(near, t0);
            far = std::min(far, t1);
            if (near > far) return false;
        }
        return true;
    }

    std::vector<CameraClash> checkCamera(const CameraPath& path, float seconds, const std::vector<SolidBox>& solids, const CameraCheckSettings& settings)
    {
        std::vector<CameraClash> clashes;
        if (!(settings.step > 0.0f)) return clashes;
        for (float time = 0.0f; time <= seconds + 1e-4f; time += settings.step) {
            const CameraPose pose = path.at(time);
            const Lens::Vec3 toTarget = pose.target - pose.position;
            const float length = Lens::length(toTarget);
            const Lens::Vec3 direction = length > 1e-6f ? toTarget / length : Lens::Vec3{0.0f, 0.0f, -1.0f};
            for (const SolidBox& solid : solids) {
                if (solid.max.y - solid.min.y < settings.flatHeight) continue;
                if (distanceToBox(pose.position, solid) < settings.clearance) {
                    clashes.push_back({time, CameraClash::Kind::Inside, solid.name, pose.position, solid.min, solid.max});
                } else if (segmentMeetsBox(pose.position, direction, std::min(settings.lookAhead, length), solid)) {
                    clashes.push_back({time, CameraClash::Kind::TooClose, solid.name, pose.position, solid.min, solid.max});
                }
            }
        }
        return clashes;
    }

} // Bench

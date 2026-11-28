#include "Scatter.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Bench {

    using Lens::Vec3;

    float unitRandom(std::mt19937& random)
    {
        return static_cast<float>(random() >> 8) / 16777216.0f;
    }

    float randomBetween(std::mt19937& random, float low, float high)
    {
        return low + (high - low) * unitRandom(random);
    }

    std::vector<Spot> alongLine(const Vec3& a, const Vec3& b, const LineSpec& spec, std::mt19937& random)
    {
        std::vector<Spot> spots;
        const Vec3 span = b - a;
        const float length = std::sqrt(span.x * span.x + span.z * span.z);
        if (length < 1.0e-4f || spec.spacing <= 0.0f) return spots;
        const Vec3 direction{span.x / length, 0.0f, span.z / length};
        const Vec3 left{-direction.z, 0.0f, direction.x}; // a quarter turn to the left, seen from above with +z toward the viewer: the direction rotated by 90 degrees
        const float lineYaw = std::atan2(-direction.z, direction.x) * 180.0f / std::numbers::pi_v<float>; // the yaw whose forward is along the line
        float at = spec.spacing * 0.5f * (1.0f + randomBetween(random, -spec.spacingJitter, spec.spacingJitter));
        while (at < length) {
            const float t = at / length;
            const float side = spec.sideOffset + randomBetween(random, -spec.sideJitter, spec.sideJitter);
            Vec3 position = a + direction * at + left * side;
            position.y = a.y + span.y * t;
            spots.push_back({position, lineYaw + spec.yawDegrees + randomBetween(random, -spec.yawJitter, spec.yawJitter), 1.0f + randomBetween(random, -spec.scaleJitter, spec.scaleJitter)});
            at += spec.spacing * (1.0f + randomBetween(random, -spec.spacingJitter, spec.spacingJitter));
        }
        return spots;
    }

    std::vector<Spot> scatterRect(float x0, float z0, float x1, float z1, float y, int count, float minDistance, float scaleJitter, std::mt19937& random)
    {
        std::vector<Spot> spots;
        const float lowX = std::min(x0, x1), highX = std::max(x0, x1), lowZ = std::min(z0, z1), highZ = std::max(z0, z1);
        const float minSquared = minDistance * minDistance;
        const int darts = std::max(count, 0) * 12;
        for (int i = 0; i < darts && static_cast<int>(spots.size()) < count; ++i) {
            const Vec3 p{randomBetween(random, lowX, highX), y, randomBetween(random, lowZ, highZ)};
            bool free = true;
            for (const Spot& other : spots) {
                const float dx = other.position.x - p.x, dz = other.position.z - p.z;
                if (dx * dx + dz * dz < minSquared) {
                    free = false;
                    break;
                }
            }
            if (free) spots.push_back({p, randomBetween(random, 0.0f, 360.0f), 1.0f + randomBetween(random, -scaleJitter, scaleJitter)});
        }
        return spots;
    }

    std::vector<Spot> cluster(const Vec3& centre, float radius, int count, float scaleJitter, std::mt19937& random)
    {
        std::vector<Spot> spots;
        for (int i = 0; i < count; ++i) {
            const float u = unitRandom(random);
            const float distance = radius * u * u; // thick in the middle
            const float angle = randomBetween(random, 0.0f, 2.0f * std::numbers::pi_v<float>);
            spots.push_back({centre + Vec3{std::cos(angle) * distance, 0.0f, std::sin(angle) * distance}, randomBetween(random, 0.0f, 360.0f), 1.0f + randomBetween(random, -scaleJitter, scaleJitter)});
        }
        return spots;
    }

} // Bench

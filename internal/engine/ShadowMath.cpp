#include "engine/ShadowMath.hpp"

#include <algorithm>
#include <cmath>

namespace Lens::Internal {

    void Bounds::include(const Vec3& point)
    {
        min = {std::min(min.x, point.x), std::min(min.y, point.y), std::min(min.z, point.z)};
        max = {std::max(max.x, point.x), std::max(max.y, point.y), std::max(max.z, point.z)};
    }

    void Bounds::include(const Bounds& other)
    {
        if (!other.empty()) {
            include(other.min);
            include(other.max);
        }
    }

    Vec3 Bounds::center() const
    {
        return Vec3((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f, (min.z + max.z) * 0.5f);
    }

    float Bounds::radius() const
    {
        return empty() ? 0.0f : length(max - min) * 0.5f;
    }

    Bounds transformBounds(const Vec3& localMin, const Vec3& localMax, const Mat4& model)
    {
        // The box of the eight transformed corners, without transforming them: the centre goes through the matrix, and how far the box reaches along each world axis is the sum, over the local axes,
        // of the matrix's column (without its sign) times half the box's size along that axis. The same box, for a third of the work: this is asked for every entity, every frame.
        const Vec3 center = (localMin + localMax) * 0.5f;
        const Vec3 half = (localMax - localMin) * 0.5f;
        const Vec3 worldCenter = (model * Vec4{center.x, center.y, center.z, 1.0f}).xyz();
        const Vec3 reach{std::fabs(model[0][0]) * half.x + std::fabs(model[1][0]) * half.y + std::fabs(model[2][0]) * half.z,
                         std::fabs(model[0][1]) * half.x + std::fabs(model[1][1]) * half.y + std::fabs(model[2][1]) * half.z,
                         std::fabs(model[0][2]) * half.x + std::fabs(model[1][2]) * half.y + std::fabs(model[2][2]) * half.z};
        Bounds result;
        result.min = worldCenter - reach;
        result.max = worldCenter + reach;
        return result;
    }

    DirectionalShadow fitDirectionalShadow(const Bounds& casters, const Vec3& lightDirection, uint32_t resolution)
    {
        DirectionalShadow shadow;
        if (casters.empty() || resolution == 0 || length(lightDirection) < 1e-6f) {
            return shadow;
        }

        const Vec3 direction = normalize(lightDirection);
        const float radius = std::max(casters.radius(), 0.001f);
        // Two directions across the light's view; the world's up unless the light shines straight up or down.
        const Vec3 worldUp = std::abs(direction.y) > 0.99f ? Vec3::unitZ() : Vec3::unitY();
        const Vec3 right = normalize(cross(direction, worldUp));
        const Vec3 up = cross(right, direction);

        shadow.texelWorldSize = 2.0f * radius / static_cast<float>(resolution);

        // Move the centre to a whole number of pixels along the two directions across the view, so that a pixel of the map always covers the same
        // part of the world: nothing crawls along the edges of a shadow when the casters move a little.
        Vec3 center = casters.center();
        const float across = dot(center, right);
        const float upward = dot(center, up);
        center = center - right * std::fmod(across, shadow.texelWorldSize) - up * std::fmod(upward, shadow.texelWorldSize);

        const Mat4 view = Mat4::lookAt(center - direction * radius, center, up);
        const Mat4 projection = Mat4::orthographic(-radius, radius, -radius, radius, 0.0f, 2.0f * radius);
        shadow.viewProjection = projection * view;
        shadow.normalOffset = 1.5f * shadow.texelWorldSize;
        shadow.depthBias = 2.0f * shadow.texelWorldSize / (2.0f * radius); // two pixels' worth of depth
        return shadow;
    }

} // Lens::Internal

#include "engine/geometry/ShadowMath.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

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

    std::array<float, maxShadowCascades> cascadeSplits(float nearPlane, float farthest, uint32_t count, float lambda)
    {
        std::array<float, maxShadowCascades> splits{};
        count = std::clamp<uint32_t>(count, 1, maxShadowCascades);
        const float near = std::max(nearPlane, 1e-3f);
        const float far = std::max(farthest, near);
        for (uint32_t i = 0; i < count; ++i) {
            const float fraction = static_cast<float>(i + 1) / static_cast<float>(count);
            const float even = near + (far - near) * fraction;
            const float growing = near * std::pow(far / near, fraction);
            splits[i] = lambda * growing + (1.0f - lambda) * even;
        }
        splits[count - 1] = far; // the last ends exactly where the shadows end
        return splits;
    }

    SliceSphere sliceSphere(const ShadowCamera& camera, float sliceNear, float sliceFar)
    {
        // The slice is a piece of a pyramid: at the distance d it is a rectangle of 2*d*tan*aspect by 2*d*tan. The smallest sphere on its axis that holds its eight corners touches the four
        // far corners, and the near ones too when the slice is deep; when it is shallow, the sphere around the far rectangle is the answer. (The same as the way of Dimitrov, 2007.)
        const float tanY = camera.tanHalfFovY;
        const float tanX = tanY * camera.aspect;
        const float k2 = tanX * tanX + tanY * tanY;
        float depth = 0.5f * (sliceNear + sliceFar) * (1.0f + k2);
        if (depth > sliceFar) depth = sliceFar;
        const float radius = std::sqrt(k2 * sliceFar * sliceFar + (sliceFar - depth) * (sliceFar - depth));

        // The camera's place and the way it looks, from the view matrix (a rigid motion: the inverse is the transpose of the turn).
        const Mat4 world = camera.view.inverse();
        const Vec3 position = world[3].xyz();
        const Vec3 forward = -world[2].xyz();
        return {position + forward * depth, radius};
    }

    LightAxes lightAxes(const Vec3& lightDirection)
    {
        LightAxes axes;
        axes.direction = normalize(lightDirection);
        // Two directions across the light's view; the world's up unless the light shines straight up or down.
        const Vec3 worldUp = std::abs(axes.direction.y) > 0.99f ? Vec3::unitZ() : Vec3::unitY();
        axes.right = normalize(cross(axes.direction, worldUp));
        axes.up = cross(axes.right, axes.direction);
        return axes;
    }

    ShadowCascade fitCascade(const SliceSphere& slice, const Bounds& casters, const Vec3& lightDirection, uint32_t resolution)
    {
        ShadowCascade cascade;
        if (!(slice.radius > 0.0f) || resolution == 0 || length(lightDirection) < 1e-6f) {
            return cascade;
        }

        const LightAxes axes = lightAxes(lightDirection);
        const float radius = slice.radius;
        cascade.texelWorldSize = 2.0f * radius / static_cast<float>(resolution);

        // Move the centre to a whole number of pixels along the two directions across the view, so that a pixel of the map always covers the same
        // part of the world: nothing crawls along the edges of a shadow when the camera moves a little.
        Vec3 center = slice.center;
        const float across = dot(center, axes.right);
        const float upward = dot(center, axes.up);
        center = center - axes.right * std::fmod(across, cascade.texelWorldSize) - axes.up * std::fmod(upward, cascade.texelWorldSize);

        // How deep the box is along the light: from the sphere's side that faces the light, or the farthest caster toward the light if that is further, to the sphere's far side.
        const float along = dot(center, axes.direction);
        float start = along - radius;
        if (!casters.empty()) {
            float nearest = std::numeric_limits<float>::max();
            for (int corner = 0; corner < 8; ++corner) {
                const Vec3 point{(corner & 1) != 0 ? casters.max.x : casters.min.x, (corner & 2) != 0 ? casters.max.y : casters.min.y, (corner & 4) != 0 ? casters.max.z : casters.min.z};
                nearest = std::min(nearest, dot(point, axes.direction));
            }
            start = std::min(start, nearest);
        }
        const float depth = along + radius - start;

        const Mat4 view = Mat4::lookAt(center - axes.direction * (along - start), center, axes.up);
        const Mat4 projection = Mat4::orthographic(-radius, radius, -radius, radius, 0.0f, depth);
        cascade.viewProjection = projection * view;
        cascade.normalOffset = 1.5f * cascade.texelWorldSize;
        cascade.depthBias = 2.0f * cascade.texelWorldSize / depth; // two pixels' worth of depth
        cascade.depthRange = depth;
        return cascade;
    }

} // Lens::Internal

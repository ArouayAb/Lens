#include "engine/ShadowMath.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <cmath>

namespace Lens::Internal {

    void Bounds::include(const Vec3& point)
    {
        LENS_LOG_BEGIN(trace, "Bounds::include", point);
        min = {std::min(min.x, point.x), std::min(min.y, point.y), std::min(min.z, point.z)};
        max = {std::max(max.x, point.x), std::max(max.y, point.y), std::max(max.z, point.z)};
        LENS_LOG_END(trace, "Bounds::include");
    }

    void Bounds::include(const Bounds& other)
    {
        LENS_LOG_BEGIN(trace, "Bounds::include", other);
        if (!other.empty()) {
            include(other.min);
            include(other.max);
        }
        LENS_LOG_END(trace, "Bounds::include");
    }

    Vec3 Bounds::center() const
    {
        LENS_LOG_BEGIN(trace, "Bounds::center");
        LENS_RETURN(trace, "Bounds::center", Vec3((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f, (min.z + max.z) * 0.5f));
    }

    float Bounds::radius() const
    {
        LENS_LOG_BEGIN(trace, "Bounds::radius");
        LENS_RETURN(trace, "Bounds::radius", empty() ? 0.0f : length(max - min) * 0.5f);
    }

    Bounds transformBounds(const Vec3& localMin, const Vec3& localMax, const Mat4& model)
    {
        LENS_LOG_BEGIN(trace, "transformBounds", localMin, localMax, model);
        Bounds result;
        for (int corner = 0; corner < 8; ++corner) {
            const Vec3 local{(corner & 1) != 0 ? localMax.x : localMin.x, (corner & 2) != 0 ? localMax.y : localMin.y,
                             (corner & 4) != 0 ? localMax.z : localMin.z};
            result.include((model * Vec4{local.x, local.y, local.z, 1.0f}).xyz());
        }
        LENS_RETURN(trace, "transformBounds", result);
    }

    DirectionalShadow fitDirectionalShadow(const Bounds& casters, const Vec3& lightDirection, uint32_t resolution)
    {
        LENS_LOG_BEGIN(debug, "fitDirectionalShadow", casters, lightDirection, resolution);
        DirectionalShadow shadow;
        if (casters.empty() || resolution == 0 || length(lightDirection) < 1e-6f) {
            LENS_RETURN(debug, "fitDirectionalShadow", shadow);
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
        LENS_RETURN(debug, "fitDirectionalShadow", shadow);
    }

} // Lens::Internal

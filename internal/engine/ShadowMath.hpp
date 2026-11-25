#pragma once

#include <lens/core/Math.hpp>
#include "util/Log.hpp"
#include <cstdint>
#include <limits>

namespace Lens::Internal {

    // A box in the world, grown by including points and other boxes. Starts empty.
    struct Bounds {
        Vec3 min{std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
        Vec3 max{std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest(), std::numeric_limits<float>::lowest()};

        [[nodiscard]] bool empty() const noexcept { return min.x > max.x; }
        void include(const Vec3& point);
        void include(const Bounds& other);
        [[nodiscard]] Vec3 center() const;
        // The radius of the sphere around the box (half its diagonal).
        [[nodiscard]] float radius() const;
    };

    // The box in the world that a box in an object's own space (from `localMin` to `localMax`) takes up once the object is placed by `model`.
    [[nodiscard]] Bounds transformBounds(const Vec3& localMin, const Vec3& localMax, const Mat4& model);

    // How a directional light sees the scene for its shadow map.
    struct DirectionalShadow {
        Mat4 viewProjection;       // the world as the light sees it: an orthographic box, depth 0 (near) to 1 (far)
        float texelWorldSize{0};   // how much of the world one pixel of the shadow map covers
        float depthBias{0};        // how far (in depth, 0..1) a surface may lie behind the stored depth and still count as lit
        float normalOffset{0};     // how far (in world units) a surface point is moved along its normal before it is looked up
    };

    // Fits an orthographic view along `lightDirection` (the way the light travels; need not have length 1) around everything inside `casters`,
    // for a shadow map of `resolution` by `resolution` pixels. The box is the sphere around the casters, so it does not change when the light
    // turns, and its centre is moved in whole pixels of the map, so shadows do not shimmer when things move. The bias and the offset follow the
    // size of a pixel of the map. Returns the identity matrix for empty casters.
    [[nodiscard]] DirectionalShadow fitDirectionalShadow(const Bounds& casters, const Vec3& lightDirection, uint32_t resolution);

} // Lens::Internal

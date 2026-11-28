#pragma once

#include <lens/core/Math.hpp>
#include <array>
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

    // The most cascades the sun's shadow has.
    inline constexpr uint32_t maxShadowCascades = 4;

    // What the shadows need of the camera: where it is and how it looks (to cut what it sees into slices), and how far.
    struct ShadowCamera {
        Mat4 view;            // world -> camera space (the camera looks down -z)
        float tanHalfFovY{0}; // the tangent of half the vertical opening angle
        float aspect{1};      // width / height
        float nearPlane{0.1f};
        float farPlane{100.0f};
    };

    // Where the camera's view ends for each of `count` cascades (distances in front of the camera): the slices run from the near plane to `farthest`. A mix of two ways to cut it, even
    // slices (steady, but wasteful near the camera) and slices that grow by the same factor each (every slice covers as many pixels of the picture as the last: the ideal, which starves the first of
    // light). `lambda` is the part of the second, from 0 to 1.
    [[nodiscard]] std::array<float, maxShadowCascades> cascadeSplits(float nearPlane, float farthest, uint32_t count, float lambda = 0.75f);

    // The smallest sphere that holds a slice of the camera's view, between the distances `sliceNear` and `sliceFar` in front of it. A sphere, because its size does not change when the camera
    // turns, so the shadow map of the slice keeps the same size of pixel and does not shimmer.
    struct SliceSphere {
        Vec3 center;
        float radius{0};
    };
    [[nodiscard]] SliceSphere sliceSphere(const ShadowCamera& camera, float sliceNear, float sliceFar);

    // How the sun sees one slice of the camera's view, for its part (a cascade) of the shadow map.
    struct ShadowCascade {
        Mat4 viewProjection;       // the world as the light sees it: an orthographic box around the slice, depth 0 (near) to 1 (far)
        float texelWorldSize{0};   // how much of the world one pixel of the cascade covers
        float depthBias{0};        // how far (in depth, 0..1) a surface may lie behind the stored depth and still count as lit
        float depthRange{0};       // how deep the box is along the light, in world units: depth 0..1 is this many metres (what turns a difference of depths into a distance)
        float normalOffset{0};     // how far (in world units) a surface point is moved along its normal before it is looked up
        float splitFar{0};         // where the slice ends: its distance in front of the camera
        float blendStart{0};       // where the shader starts to blend it into the next slice (or, for the last, into light), up to splitFar
        // Where the cascade is in the shadow map (an atlas of tiles), in the map's own 0..1 coordinates.
        float uvOffsetX{0};
        float uvOffsetY{0};
        float uvScale{1};
        float uvTexel{0};          // the size of one pixel of the map (not of the tile) in the same coordinates: what the shader's filter steps by
    };

    // Fits an orthographic view along `lightDirection` (the way the light travels; need not have length 1) around the sphere of a slice, for a cascade of `resolution` by `resolution` pixels.
    // The box is deep enough to hold `casters` (the box around what can cast onto the slice, empty for none) between the sphere and the light. Its centre is moved in whole pixels of the map, so
    // shadows do not shimmer when the camera moves. The bias and the offset follow the size of a pixel. Returns the identity matrix for an empty sphere, no resolution or no direction.
    [[nodiscard]] ShadowCascade fitCascade(const SliceSphere& slice, const Bounds& casters, const Vec3& lightDirection, uint32_t resolution);

    // The two directions across a light's view (the same that fitCascade uses): a caster is on the same side of the view as a point when its place along these two is.
    struct LightAxes {
        Vec3 direction; // the way the light travels, length 1
        Vec3 right;
        Vec3 up;
    };
    [[nodiscard]] LightAxes lightAxes(const Vec3& lightDirection);

} // Lens::Internal

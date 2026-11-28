#pragma once

#include <array>
#include <lens/core/Math.hpp>
#include "engine/geometry/ShadowMath.hpp"

namespace Lens::Internal {

    // What a camera can see: the six planes of its view volume, from the matrix that takes the world to clip space (view and projection, depth 0 at the near plane and 1 at the far one, as
    // everywhere in Lens). It answers one question: could this box be seen? The answer is conservative, which is the point of a test that decides what is not drawn: **it says no only when the box
    // is certainly outside**. A box that is outside but near a corner of the volume may still be said to be inside (and is drawn, for nothing), and a box that is seen is never said to be
    // outside. A box with a number that is not a number is said to be inside: the thing is drawn as it would be without the test.
    class Frustum {
    public:
        // `worldToClip` is projection times view.
        explicit Frustum(const Mat4& worldToClip);

        // Whether any part of the box may be inside the volume.
        [[nodiscard]] bool intersects(const Bounds& box) const;

        // The eight corners of the volume, in the world: the four of the near plane, then the four of the far plane. (Numbers that are not numbers for a matrix that cannot be inverted.)
        [[nodiscard]] const std::array<Vec3, 8>& corners() const { return corners_; }

    private:
        // A plane: the points p with dot(normal, p) + distance >= 0 are on the inside. The normal is not of length 1, which a test of a box against a plane does not need.
        struct Plane {
            Vec3 normal;
            float distance;
        };
        std::array<Plane, 6> planes_; // left, right, bottom, top, near, far
        std::array<Vec3, 8> corners_;
    };

} // Lens::Internal

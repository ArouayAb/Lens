#pragma once

#include <cstdint>
#include <lens/core/Math.hpp>

namespace Lens::Internal {

    // The numbers behind temporal anti-aliasing, apart from the GPU so they can be tested.

    // How many different shifts the sequence goes through before it starts again.
    inline constexpr uint32_t taaSequenceLength = 8;

    // The shift of frame `frame`, in pixels, each part from -0.5 to 0.5 (a Halton sequence with bases 2 and 3, which spreads the points evenly however many are taken).
    [[nodiscard]] Vec2 taaJitter(uint32_t frame);

    // The projection moved so that everything is drawn `pixels` to the right and down the picture (the framebuffer's axes), on a picture of `width` by `height` pixels. A point straight ahead of the camera
    // lands that far from the middle of the picture.
    [[nodiscard]] Mat4 jitteredProjection(const Mat4& projection, Vec2 pixels, uint32_t width, uint32_t height);

    // The matrix that takes a point in the camera space of this frame to the clip space of the last frame: the last frame's projection and view times the inverse of this frame's view.
    [[nodiscard]] Mat4 reprojection(const Mat4& previousViewProjection, const Mat4& view);

} // Lens::Internal

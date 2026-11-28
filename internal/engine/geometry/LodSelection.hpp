#pragma once

#include <cstddef>
#include <lens/core/Math.hpp>
#include <span>
#include "engine/geometry/Mesh.hpp"

namespace Lens::Internal {

    // Which level of detail of a mesh to draw. The coarser a level, the bigger its error (a share of the mesh's radius, see MeshLod); seen from `distance` metres, an error of e metres covers
    // e * pixelsPerMetre / distance pixels on the screen. The level drawn is the coarsest whose error covers no more than `maxPixelError` pixels, so a smaller triangle count is never visible as more than
    // that. `pixelsPerMetre` is the height of the picture in pixels over twice the tangent of half the field of view (the pixels one metre covers at a distance of one metre). `worldRadius` is the radius
    // of the mesh as the entity draws it (its own radius times the largest scale). A `maxPixelError` of 0 or less switches levels of detail off: the full mesh, always. The errors are of the levels
    // from the full mesh (0) to the coarsest, and grow.
    [[nodiscard]] size_t selectLodLevel(std::span<const float> errors, float worldRadius, float distance, float pixelsPerMetre, float maxPixelError) noexcept;

    // The levels a thing is drawn with: `level`, and while it changes to the next coarser one, that one too, which fades in as `level` fades out (a cross-fade by dithering, so the change is not a jump).
    // `weight` is how much of the next level is shown, from 0 (none) to 1 (all of it: then it is `level` itself and there is no transition).
    struct LodChoice {
        size_t level{0};
        size_t next{0};     // level + 1 while fading, else equal to level
        float weight{0.0f};
        [[nodiscard]] bool fading() const noexcept { return next != level; }
    };

    // How far past its limit a level's error may be before the fade to it starts: it fades in from an error of `limit * (1 + fadeBand)` down to `limit`.
    inline constexpr float lodFadeBand = 0.5f;

    // Like selectLodLevel, with the fade: where the error of the next level is within the fade band above the allowed pixels, the thing is drawn with both, the next one fading in. A `maxPixelError` of 0
    // or less, or nothing sensible to go by, gives the full mesh and no fade.
    [[nodiscard]] LodChoice selectLod(std::span<const float> errors, float worldRadius, float distance, float pixelsPerMetre, float maxPixelError) noexcept;

    // What the level of detail of a thing depends on in a frame.
    struct LodView {
        Vec3 cameraPosition;
        float pixelsPerMetre{0.0f};
        float maxPixelError{0.0f};   // 0 or less: levels of detail are off
    };

    // The level of `mesh` to draw placed in the world by `model`: from the distance of the mesh's middle to the camera and its size as it is drawn (its radius times the largest scale of the matrix).
    [[nodiscard]] size_t lodLevelFor(const Mesh& mesh, const Mat4& model, const LodView& view) noexcept;
    // The same with the fade (see LodChoice).
    [[nodiscard]] LodChoice lodChoiceFor(const Mesh& mesh, const Mat4& model, const LodView& view) noexcept;

    // The pixels one metre covers at one metre for a camera that looks through `fovYRadians` at a picture `heightPixels` tall.
    [[nodiscard]] float pixelsPerMetre(float fovYRadians, float heightPixels) noexcept;

} // Lens::Internal

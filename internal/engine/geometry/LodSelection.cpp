#include "engine/geometry/LodSelection.hpp"

#include <algorithm>
#include <cmath>

namespace Lens::Internal {

    size_t selectLodLevel(std::span<const float> errors, float worldRadius, float distance, float pixelsPerMetre, float maxPixelError) noexcept
    {
        if (errors.size() < 2 || !(maxPixelError > 0.0f) || !(distance > 0.0f) || !(worldRadius > 0.0f) || !(pixelsPerMetre > 0.0f)) return 0;
        // The error of a level in pixels is error * scale; the largest error that is allowed is maxPixelError / scale.
        const float scale = worldRadius * pixelsPerMetre / distance;
        size_t chosen = 0;
        for (size_t level = 1; level < errors.size(); ++level) {
            if (errors[level] * scale <= maxPixelError) chosen = level;
            else break; // the errors grow, so none after this one is allowed
        }
        return chosen;
    }

    size_t lodLevelFor(const Mesh& mesh, const Mat4& model, const LodView& view) noexcept
    {
        if (mesh.levelCount() < 2 || !(view.maxPixelError > 0.0f)) return 0;
        const Vec3 middle = (mesh.boundsMin() + mesh.boundsMax()) * 0.5f;
        const Vec3 world = (model * Vec4{middle.x, middle.y, middle.z, 1.0f}).xyz();
        const auto axisScale = [&](size_t column) { return length(model[column].xyz()); };
        const float scale = std::max({axisScale(0), axisScale(1), axisScale(2)});
        return selectLodLevel(mesh.levelErrors(), mesh.radius() * scale, length(world - view.cameraPosition), view.pixelsPerMetre, view.maxPixelError);
    }

    LodChoice selectLod(std::span<const float> errors, float worldRadius, float distance, float pixelsPerMetre, float maxPixelError) noexcept
    {
        const size_t level = selectLodLevel(errors, worldRadius, distance, pixelsPerMetre, maxPixelError);
        if (level + 1 >= errors.size()) return {level, level, 0.0f};
        const float scale = worldRadius * pixelsPerMetre / distance; // selectLodLevel gave a level, so these are all sensible
        const float nextError = errors[level + 1] * scale;           // over the limit (else it would have been chosen)
        const float upper = maxPixelError * (1.0f + lodFadeBand);
        if (!(nextError < upper)) return {level, level, 0.0f};
        const float weight = (upper - nextError) / (upper - maxPixelError);
        return {level, level + 1, weight};
    }

    LodChoice lodChoiceFor(const Mesh& mesh, const Mat4& model, const LodView& view) noexcept
    {
        if (mesh.levelCount() < 2 || !(view.maxPixelError > 0.0f)) return {};
        const Vec3 middle = (mesh.boundsMin() + mesh.boundsMax()) * 0.5f;
        const Vec3 world = (model * Vec4{middle.x, middle.y, middle.z, 1.0f}).xyz();
        const auto axisScale = [&](size_t column) { return length(model[column].xyz()); };
        const float scale = std::max({axisScale(0), axisScale(1), axisScale(2)});
        return selectLod(mesh.levelErrors(), mesh.radius() * scale, length(world - view.cameraPosition), view.pixelsPerMetre, view.maxPixelError);
    }

    float pixelsPerMetre(float fovYRadians, float heightPixels) noexcept
    {
        const float half = std::tan(fovYRadians * 0.5f);
        return half > 0.0f ? heightPixels / (2.0f * half) : 0.0f;
    }

} // Lens::Internal

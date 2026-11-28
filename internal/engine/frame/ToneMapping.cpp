#include "engine/frame/ToneMapping.hpp"

#include <algorithm>
#include <cmath>

namespace Lens::Internal {

    namespace {

        float acesOf(float x)
        {
            x = std::max(x, 0.0f);
            const float mapped = (x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f);
            const float clamped = std::clamp(mapped, 0.0f, 1.0f);
            return clamped;
        }

        Vec3 neutral(Vec3 color)
        {
            color = {std::max(color.x, 0.0f), std::max(color.y, 0.0f), std::max(color.z, 0.0f)};
            constexpr float startCompression = 0.8f - 0.04f;
            constexpr float desaturation = 0.15f;
            const float lowest = std::min(color.x, std::min(color.y, color.z));
            const float offset = lowest < 0.08f ? lowest - 6.25f * lowest * lowest : 0.04f;
            color = {color.x - offset, color.y - offset, color.z - offset};
            const float peak = std::max(color.x, std::max(color.y, color.z));
            if (peak < startCompression) { return color; }
            constexpr float d = 1.0f - startCompression;
            const float newPeak = 1.0f - d * d / (peak + d - startCompression);
            const float scale = newPeak / peak;
            color = {color.x * scale, color.y * scale, color.z * scale};
            const float g = 1.0f - 1.0f / (desaturation * (peak - newPeak) + 1.0f);
            const Vec3 result{color.x + (newPeak - color.x) * g, color.y + (newPeak - color.y) * g, color.z + (newPeak - color.z) * g};
            return result;
        }

    } // namespace

    Vec3 toneMap(const Vec3& color, ToneMapper mapper)
    {
        switch (mapper) {
            case ToneMapper::Aces: return Vec3(acesOf(color.x), acesOf(color.y), acesOf(color.z));
            case ToneMapper::Reinhard: {
                const auto reinhard = [](float x) { x = std::max(x, 0.0f); return x / (1.0f + x); };
                return Vec3(reinhard(color.x), reinhard(color.y), reinhard(color.z));
            }
            case ToneMapper::Neutral: return neutral(color);
            case ToneMapper::Linear: break;
        }
        return Vec3(std::clamp(color.x, 0.0f, 1.0f), std::clamp(color.y, 0.0f, 1.0f), std::clamp(color.z, 0.0f, 1.0f));
    }

    Vec3 colorGrade(const Vec3& input, const ColorGrade& grade)
    {
        Vec3 color = input;
        if (grade.warmth != 0.0f) color = {color.x * (1.0f + 0.2f * grade.warmth), color.y, color.z * (1.0f - 0.2f * grade.warmth)};
        if (grade.saturation != 1.0f) {
            const float luma = color.x * 0.2126f + color.y * 0.7152f + color.z * 0.0722f;
            color = {std::max(luma + (color.x - luma) * grade.saturation, 0.0f), std::max(luma + (color.y - luma) * grade.saturation, 0.0f), std::max(luma + (color.z - luma) * grade.saturation, 0.0f)};
        }
        if (grade.contrast != 1.0f) {
            const auto around = [&](float x) { return gradePivot * std::pow(std::max(x, 1e-4f) / gradePivot, grade.contrast); };
            color = {around(color.x), around(color.y), around(color.z)};
        }
        return {std::clamp(color.x, 0.0f, 1.0f), std::clamp(color.y, 0.0f, 1.0f), std::clamp(color.z, 0.0f, 1.0f)};
    }

    float vignetteFactor(float u, float v, const ColorGrade& grade)
    {
        if (grade.vignette <= 0.0f) return 1.0f;
        const float x = u * 2.0f - 1.0f;
        const float y = v * 2.0f - 1.0f;
        const float distance = std::sqrt(x * x + y * y) / 1.41421356f; // 0 in the middle, 1 at the corners
        const float t = std::clamp((distance - grade.vignetteRadius) / std::max(1.0f - grade.vignetteRadius, 1e-4f), 0.0f, 1.0f);
        return 1.0f - grade.vignette * (t * t * (3.0f - 2.0f * t));
    }

    float exposureFactor(float stops)
    {
        return std::exp2(stops);
    }

    float linearToSrgb(float linear)
    {
        linear = std::clamp(linear, 0.0f, 1.0f);
        return linear <= 0.0031308f ? linear * 12.92f : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f;
    }

} // Lens::Internal

#include "engine/ToneMapping.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <cmath>

namespace Lens::Internal {

    namespace {

        float acesOf(float x)
        {
            LENS_LOG_BEGIN(trace, "acesOf", x);
            x = std::max(x, 0.0f);
            const float mapped = (x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f);
            // A copy: std::clamp returns a reference, and LENS_RETURN would keep it past the temporaries 0.0f and 1.0f (see docs/logging.md).
            const float clamped = std::clamp(mapped, 0.0f, 1.0f);
            LENS_RETURN(trace, "acesOf", clamped);
        }

        Vec3 neutral(Vec3 color)
        {
            LENS_LOG_BEGIN(trace, "neutral", color);
            color = {std::max(color.x, 0.0f), std::max(color.y, 0.0f), std::max(color.z, 0.0f)};
            constexpr float startCompression = 0.8f - 0.04f;
            constexpr float desaturation = 0.15f;
            const float lowest = std::min(color.x, std::min(color.y, color.z));
            const float offset = lowest < 0.08f ? lowest - 6.25f * lowest * lowest : 0.04f;
            color = {color.x - offset, color.y - offset, color.z - offset};
            const float peak = std::max(color.x, std::max(color.y, color.z));
            if (peak < startCompression) { LENS_LOG_END(trace, "neutral", color); return color; }
            constexpr float d = 1.0f - startCompression;
            const float newPeak = 1.0f - d * d / (peak + d - startCompression);
            const float scale = newPeak / peak;
            color = {color.x * scale, color.y * scale, color.z * scale};
            const float g = 1.0f - 1.0f / (desaturation * (peak - newPeak) + 1.0f);
            const Vec3 result{color.x + (newPeak - color.x) * g, color.y + (newPeak - color.y) * g, color.z + (newPeak - color.z) * g};
            LENS_LOG_END(trace, "neutral", result);
            return result;
        }

    } // namespace

    Vec3 toneMap(const Vec3& color, ToneMapper mapper)
    {
        LENS_LOG_BEGIN(trace, "toneMap", color, mapper);
        switch (mapper) {
            case ToneMapper::Aces: LENS_RETURN(trace, "toneMap", Vec3(acesOf(color.x), acesOf(color.y), acesOf(color.z)));
            case ToneMapper::Reinhard: {
                const auto reinhard = [](float x) { x = std::max(x, 0.0f); return x / (1.0f + x); };
                LENS_RETURN(trace, "toneMap", Vec3(reinhard(color.x), reinhard(color.y), reinhard(color.z)));
            }
            case ToneMapper::Neutral: LENS_RETURN(trace, "toneMap", neutral(color));
            case ToneMapper::Linear: break;
        }
        LENS_RETURN(trace, "toneMap", Vec3(std::clamp(color.x, 0.0f, 1.0f), std::clamp(color.y, 0.0f, 1.0f), std::clamp(color.z, 0.0f, 1.0f)));
    }

    float exposureFactor(float stops)
    {
        LENS_LOG_BEGIN(trace, "exposureFactor", stops);
        LENS_RETURN(trace, "exposureFactor", std::exp2(stops));
    }

    float linearToSrgb(float linear)
    {
        LENS_LOG_BEGIN(trace, "linearToSrgb", linear);
        linear = std::clamp(linear, 0.0f, 1.0f);
        LENS_RETURN(trace, "linearToSrgb", linear <= 0.0031308f ? linear * 12.92f : 1.055f * std::pow(linear, 1.0f / 2.4f) - 0.055f);
    }

} // Lens::Internal

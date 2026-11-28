#include "engine/frame/TaaMath.hpp"

namespace Lens::Internal {

    namespace {

        float halton(uint32_t index, uint32_t base)
        {
            float result = 0.0f;
            float fraction = 1.0f;
            while (index > 0) {
                fraction /= static_cast<float>(base);
                result += fraction * static_cast<float>(index % base);
                index /= base;
            }
            return result;
        }

    } // namespace

    Vec2 taaJitter(uint32_t frame)
    {
        const uint32_t index = frame % taaSequenceLength + 1; // from 1: the first point of the sequence is the corner
        return {halton(index, 2) - 0.5f, halton(index, 3) - 0.5f};
    }

    Mat4 jitteredProjection(const Mat4& projection, Vec2 pixels, uint32_t width, uint32_t height)
    {
        // clip.xy gains column 2 times the depth in front of the camera, and the division by w (that depth) gives the minus sign. A picture is two units wide in clip space.
        Mat4 result = projection;
        result[2][0] -= pixels.x * 2.0f / static_cast<float>(width);
        result[2][1] -= pixels.y * 2.0f / static_cast<float>(height);
        return result;
    }

    Mat4 reprojection(const Mat4& previousViewProjection, const Mat4& view)
    {
        return previousViewProjection * view.inverse();
    }

} // Lens::Internal

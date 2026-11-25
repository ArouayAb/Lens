#pragma once

// Helpers of the math tests: a deterministic random generator, and conversions to GLM, which is only a reference here (nothing else uses it).

#define GLM_FORCE_DEPTH_ZERO_TO_ONE // Vulkan-style depth range, like our projection matrices
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <lens/core/Math.hpp>

using namespace Lens;

namespace LensTest {

    // A tiny deterministic random number generator, so the tests are reproducible.
    struct Random {
        uint32_t state{12345};
        float next() // 0..1
        {
            state = state * 1664525u + 1013904223u;
            return static_cast<float>(state >> 8) / static_cast<float>(1u << 24);
        }
        float range(float low, float high) { return low + (high - low) * next(); }
        Vec3 vec3(float limit = 5.0f) { return {range(-limit, limit), range(-limit, limit), range(-limit, limit)}; }
        Vec3 unitVec3() { return normalize(vec3(1.0f) + Vec3{0.01f, 0.0f, 0.0f}); }
        Quat quat() { return Quat::angleAxis(Angle::radians(range(-3.1f, 3.1f)), unitVec3()); }
    };

    inline glm::vec3 toGlm(const Vec3& v) { return {v.x, v.y, v.z}; }
    inline glm::quat toGlm(const Quat& q) { return {q.w, q.x, q.y, q.z}; }
    inline glm::mat4 toGlm(const Mat4& m)
    {
        glm::mat4 result;
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r) result[c][r] = m[static_cast<size_t>(c)][static_cast<size_t>(r)];
        return result;
    }

    inline bool same(const glm::mat4& expected, const Mat4& actual, float tolerance = 1e-5f)
    {
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r)
                if (!approxEqual(expected[c][r], actual[static_cast<size_t>(c)][static_cast<size_t>(r)], tolerance)) return false;
        return true;
    }

    inline bool same(const glm::vec3& expected, const Vec3& actual, float tolerance = 1e-5f)
    {
        return approxEqual(expected.x, actual.x, tolerance) && approxEqual(expected.y, actual.y, tolerance) && approxEqual(expected.z, actual.z, tolerance);
    }

    inline bool same(const glm::quat& expected, const Quat& actual, float tolerance = 1e-5f)
    {
        return approxEqual(Quat{expected.w, expected.x, expected.y, expected.z}, actual, tolerance);
    }

} // namespace LensTest

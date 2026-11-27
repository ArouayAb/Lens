#include "engine/Lights.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

namespace Lens::Internal {

    FrameLights gatherLights(const SceneImpl& scene, const Vec3& cameraPosition)
    {
        std::vector<LightCandidate> scratch;
        return gatherLights(scene, cameraPosition, scratch);
    }

    FrameLights gatherLights(const SceneImpl& scene, const Vec3& cameraPosition, std::vector<LightCandidate>& candidates)
    {
        FrameLights lights;

        // The directional light: the first one in the scene, or the default sun when there is none.
        DirectionalLight directional;
        for (const auto [entity, light] : scene.registry().view<const DirectionalLight>().each()) {
            directional = light;
            break;
        }
        lights.lightDirection = Vec4{normalize(directional.direction), 0.0f};
        lights.lightColor = Vec4{directional.color.rgb() * directional.intensity, 0.0f};

        const Color ambient = scene.ambient();
        lights.ambient = Vec4{ambient.r, ambient.g, ambient.b, 0.0f};

        candidates.clear();
        for (const auto [entity, light] : scene.registry().view<const PointLight>().each()) {
            if (light.intensity <= 0.0f || light.radius <= 0.0f) {
                continue;
            }
            const Vec3 position = scene.worldMatrixOf(entity)[3].xyz(); // where it is in the world, under whatever it hangs from
            const Vec3 toCamera = position - cameraPosition;
            candidates.push_back({lengthSquared(toCamera), static_cast<uint32_t>(entt::to_integral(entity)),
                                  {Vec4{position, light.radius}, Vec4{light.color.rgb() * light.intensity, 0.0f}, Vec4{0.0f, 0.0f, 0.0f, noCone}}});
        }
        for (const auto [entity, light] : scene.registry().view<const SpotLight>().each()) {
            if (light.intensity <= 0.0f || light.radius <= 0.0f || !(light.outerAngle > 0.0f)) continue;
            const Mat4 world = scene.worldMatrixOf(entity);
            const Vec3 position = world[3].xyz();
            const Vec3 axis = -world[2].xyz(); // the way the entity looks: -z, as a camera does
            if (!(lengthSquared(axis) > 1e-12f)) continue;
            const float outer = std::clamp(light.outerAngle, 0.1f, 90.0f);
            const float inner = std::clamp(light.innerAngle, 0.0f, outer - 0.05f); // always a little less than the outer: the fade has a width
            const auto cosine = [](float degrees) { return std::cos(degrees * (std::numbers::pi_v<float> / 180.0f)); };
            const Vec3 toCamera = position - cameraPosition;
            candidates.push_back({lengthSquared(toCamera), static_cast<uint32_t>(entt::to_integral(entity)),
                                  {Vec4{position, light.radius}, Vec4{light.color.rgb() * light.intensity, cosine(inner)}, Vec4{normalize(axis), cosine(outer)}}});
        }
        lights.pointLightCount = static_cast<uint32_t>(std::min(candidates.size(), maxPointLights));
        // The nearest ones, in order: the order is total (distance, then entity), so the same lights are chosen as by sorting all of them.
        std::partial_sort(candidates.begin(), candidates.begin() + lights.pointLightCount, candidates.end(), [](const LightCandidate& a, const LightCandidate& b) {
            return a.distanceSquared != b.distanceSquared ? a.distanceSquared < b.distanceSquared : a.entity < b.entity;
        });
        for (uint32_t i = 0; i < lights.pointLightCount; ++i) {
            lights.pointLights[i] = candidates[i].light;
        }
        return lights;
    }

} // Lens::Internal

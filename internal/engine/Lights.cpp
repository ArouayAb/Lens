#include "engine/Lights.hpp"

#include <algorithm>
#include <vector>

namespace Lens::Internal {

    FrameLights gatherLights(const SceneImpl& scene, const Vec3& cameraPosition)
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

        struct Candidate {
            float distanceSquared;
            uint32_t entity;
            GpuPointLight light;
        };
        std::vector<Candidate> candidates;
        for (const auto [entity, light] : scene.registry().view<const PointLight>().each()) {
            if (light.intensity <= 0.0f || light.radius <= 0.0f) {
                continue;
            }
            const Vec3 position = scene.worldMatrixOf(entity)[3].xyz(); // where it is in the world, under whatever it hangs from
            const Vec3 toCamera = position - cameraPosition;
            candidates.push_back({lengthSquared(toCamera), static_cast<uint32_t>(entt::to_integral(entity)),
                                  {Vec4{position, light.radius}, Vec4{light.color.rgb() * light.intensity, 0.0f}}});
        }
        std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
            return a.distanceSquared != b.distanceSquared ? a.distanceSquared < b.distanceSquared : a.entity < b.entity;
        });

        lights.pointLightCount = static_cast<uint32_t>(std::min(candidates.size(), maxPointLights));
        for (uint32_t i = 0; i < lights.pointLightCount; ++i) {
            lights.pointLights[i] = candidates[i].light;
        }
        return lights;
    }

} // Lens::Internal

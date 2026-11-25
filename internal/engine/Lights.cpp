#include "engine/Lights.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <vector>

namespace Lens::Internal {

    FrameLights gatherLights(const SceneImpl& scene, const Vec3& cameraPosition)
    {
        LENS_LOG_BEGIN(trace, "gatherLights", scene, cameraPosition);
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
        for (const auto [entity, transform, light] : scene.registry().view<const Transform, const PointLight>().each()) {
            if (light.intensity <= 0.0f || light.radius <= 0.0f) {
                continue;
            }
            const Vec3 toCamera = transform.position - cameraPosition;
            candidates.push_back({lengthSquared(toCamera), static_cast<uint32_t>(entt::to_integral(entity)),
                                  {Vec4{transform.position, light.radius}, Vec4{light.color.rgb() * light.intensity, 0.0f}}});
        }
        std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
            return a.distanceSquared != b.distanceSquared ? a.distanceSquared < b.distanceSquared : a.entity < b.entity;
        });

        lights.pointLightCount = static_cast<uint32_t>(std::min(candidates.size(), maxPointLights));
        for (uint32_t i = 0; i < lights.pointLightCount; ++i) {
            lights.pointLights[i] = candidates[i].light;
        }
        { LENS_LOG_END(trace, "gatherLights", lights); return lights; }
    }

} // Lens::Internal

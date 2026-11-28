#include "engine/lighting/Lights.hpp"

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

    float lightImportance(const Vec3& colour, float radius, float distanceSquared)
    {
        const float brightness = colour.x * 0.2126f + colour.y * 0.7152f + colour.z * 0.0722f;
        return brightness * radius * radius / (distanceSquared + 1.0f);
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
            const Vec3 colour = light.color.rgb() * light.intensity;
            candidates.push_back({lightImportance(colour, light.radius, lengthSquared(toCamera)), lengthSquared(toCamera), static_cast<uint32_t>(entt::to_integral(entity)),
                                  {Vec4{position, light.radius}, Vec4{colour, 0.0f}, Vec4{0.0f, 0.0f, 0.0f, noCone}}});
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
            const Vec3 colour = light.color.rgb() * light.intensity;
            candidates.push_back({lightImportance(colour, light.radius, lengthSquared(toCamera)), lengthSquared(toCamera), static_cast<uint32_t>(entt::to_integral(entity)),
                                  {Vec4{position, light.radius}, Vec4{colour, cosine(inner)}, Vec4{normalize(axis), cosine(outer)}}});
        }
        lights.pointLightCount = static_cast<uint32_t>(std::min(candidates.size(), maxPointLights));
        // The ones that matter most are kept (a total order: importance, then entity, so the choice is always the same), and put in order of distance, which the tiles of the picture count on.
        if (candidates.size() > maxPointLights) {
            std::nth_element(candidates.begin(), candidates.begin() + static_cast<std::ptrdiff_t>(maxPointLights), candidates.end(), [](const LightCandidate& a, const LightCandidate& b) {
                return a.importance != b.importance ? a.importance > b.importance : a.entity < b.entity;
            });
        }
        std::sort(candidates.begin(), candidates.begin() + lights.pointLightCount, [](const LightCandidate& a, const LightCandidate& b) {
            return a.distanceSquared != b.distanceSquared ? a.distanceSquared < b.distanceSquared : a.entity < b.entity;
        });
        for (uint32_t i = 0; i < lights.pointLightCount; ++i) {
            lights.pointLights[i] = candidates[i].light;
        }
        return lights;
    }

} // Lens::Internal

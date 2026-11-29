#include "engine/scene/EntityJson.hpp"

#include <charconv>
#include <cmath>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/common/EnumNames.hpp"
#include "engine/scene/SceneImpl.hpp"

namespace Lens::Internal {

    namespace {

        using Json = nlohmann::json;

        // A float as the shortest text that reads back as the same float, so that 0.1f is written 0.1 and not 0.10000000149011612.
        Json number(float value)
        {
            char text[32];
            const auto done = std::to_chars(text, text + sizeof text, value);
            return done.ec == std::errc{} ? Json(std::stod(std::string(text, done.ptr))) : Json(static_cast<double>(value));
        }

        Json vec3(const Vec3& value) { return Json::array({number(value.x), number(value.y), number(value.z)}); }
        Json color3(const Color& value) { return Json::array({number(value.r), number(value.g), number(value.b)}); }
        Json color4(const Color& value) { return Json::array({number(value.r), number(value.g), number(value.b), number(value.a)}); }
        Json range(float low, float high) { return low == high ? number(low) : Json::array({number(low), number(high)}); }

        // Angles come from a turn that was stored as a quaternion, so they carry rounding noise (9.999996 for 10): they are given to 1/10,000 of a degree.
        constexpr float angleStep = 10000.0f;
        float roundedDegrees(Angle angle) { return std::round(angle.degrees() * angleStep) / angleStep; }

        Json transformJson(const Transform& transform)
        {
            const EulerAngles angles = transform.rotation.toEuler();
            return {{"position", vec3(transform.position)}, {"rotation", vec3({roundedDegrees(angles.x), roundedDegrees(angles.y), roundedDegrees(angles.z)})}, {"scale", vec3(transform.scale)}};
        }

        Json cameraJson(const CameraSettings& camera, bool active)
        {
            return {{"fov", number(camera.fovY.degrees())}, {"near", number(camera.nearPlane)}, {"far", number(camera.farPlane)}, {"active", active}};
        }

        Json colliderJson(const Collider& collider)
        {
            return {{"shape", nameOf(collider.shape)}, {"size", vec3(collider.size)}, {"offset", vec3(collider.offset)}, {"trigger", collider.trigger}, {"layer", collider.layer}, {"mask", collider.mask}};
        }

        Json rigidBodyJson(const RigidBody& body)
        {
            return {{"type", nameOf(body.type)}, {"mass", number(body.mass)}, {"friction", number(body.friction)}, {"restitution", number(body.restitution)}, {"linearDamping", number(body.linearDamping)},
                    {"angularDamping", number(body.angularDamping)}, {"gravityScale", number(body.gravityScale)}, {"lockRotation", body.lockRotation}, {"continuous", body.continuous}};
        }

        Json emitterJson(const ParticleEmitter& emitter)
        {
            return {{"emitting", emitter.emitting}, {"rate", number(emitter.rate)}, {"duration", number(emitter.duration)}, {"maxParticles", emitter.maxParticles}, {"lifetime", range(emitter.lifetimeMin, emitter.lifetimeMax)},
                    {"speed", range(emitter.speedMin, emitter.speedMax)}, {"spread", number(emitter.spread)}, {"acceleration", vec3(emitter.acceleration)}, {"drag", number(emitter.drag)},
                    {"size", Json::array({number(emitter.sizeStart), number(emitter.sizeEnd)})}, {"colorStart", color4(emitter.colorStart)}, {"colorEnd", color4(emitter.colorEnd)}, {"blend", nameOf(emitter.blend)}, {"seed", emitter.seed}};
        }

    } // namespace

    Json sceneSettingsJson(const SceneImpl& scene)
    {
        const Fog fog = scene.fog();
        return {{"ambient", color3(scene.ambient())}, {"fog", {{"color", color3(fog.color)}, {"density", number(fog.density)}, {"start", number(fog.start)}, {"heightFalloff", number(fog.heightFalloff)}}}};
    }

    EntityEntry entityToJson(const SceneImpl& scene, const AssetsImpl& assets, EntityId entity)
    {
        EntityEntry entry;
        Json& json = entry.json;
        json = Json::object();
        json["name"] = scene.name(entity);
        if (const EntityId parent = scene.parent(entity); !parent.isNull()) json["parent"] = scene.name(parent);
        json["transform"] = transformJson(scene.transform(entity));
        if (const MeshRenderer* mesh = scene.component<MeshRenderer>(entity)) {
            const std::string& meshName = assets.meshName(mesh->mesh);
            if (!meshName.empty()) json["mesh"] = meshName;
            else entry.unnamed.push_back("mesh");
            if (mesh->material.valid()) {
                const std::string& materialName = assets.materialName(mesh->material);
                if (!materialName.empty()) json["material"] = materialName;
                else entry.unnamed.push_back("material");
            }
        }
        if (const CameraSettings* camera = scene.component<CameraSettings>(entity)) json["camera"] = cameraJson(*camera, scene.activeCamera() == entity);
        if (const DirectionalLight* light = scene.component<DirectionalLight>(entity)) json["light"] = {{"direction", vec3(light->direction)}, {"color", color3(light->color)}, {"intensity", number(light->intensity)}};
        if (const PointLight* light = scene.component<PointLight>(entity)) json["pointLight"] = {{"color", color3(light->color)}, {"intensity", number(light->intensity)}, {"radius", number(light->radius)}};
        if (const SpotLight* light = scene.component<SpotLight>(entity)) {
            json["spotLight"] = {{"color", color3(light->color)}, {"intensity", number(light->intensity)}, {"radius", number(light->radius)}, {"innerAngle", number(light->innerAngle)}, {"outerAngle", number(light->outerAngle)}};
        }
        if (const LightProbeVolume* volume = scene.component<LightProbeVolume>(entity)) {
            json["lightProbeVolume"] = {{"size", vec3(volume->size)}, {"count", Json::array({volume->countX, volume->countY, volume->countZ})}, {"intensity", number(volume->intensity)}};
        }
        if (const Collider* collider = scene.component<Collider>(entity)) json["collider"] = colliderJson(*collider);
        if (const RigidBody* body = scene.component<RigidBody>(entity)) json["rigidBody"] = rigidBodyJson(*body);
        if (const AudioSource* source = scene.component<AudioSource>(entity)) {
            const std::string& soundName = assets.soundName(source->sound);
            if (soundName.empty()) {
                entry.unnamed.push_back("audioSource.sound");
            } else {
                json["audioSource"] = {{"sound", soundName}, {"volume", number(source->volume)}, {"pitch", number(source->pitch)}, {"loop", source->loop}, {"playOnStart", source->playOnStart},
                                       {"spatial", source->spatial}, {"bus", nameOf(source->bus)}, {"minDistance", number(source->minDistance)}, {"maxDistance", number(source->maxDistance)}};
            }
        }
        if (const ParticleEmitter* emitter = scene.component<ParticleEmitter>(entity)) json["particleEmitter"] = emitterJson(*emitter);
        if (const char* type = scene.typeName(entity); type != nullptr && type[0] != '\0') json["type"] = type;
        return entry;
    }

} // Lens::Internal

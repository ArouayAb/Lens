#include "engine/scene/SceneLoader.hpp"
#include "util/diagnostics/Log.hpp"
#include "util/diagnostics/ScopeGuard.hpp"

#include <algorithm>
#include <array>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/common/EnumNames.hpp"
#include "engine/scene/EntityJson.hpp"
#include "engine/scene/SceneImpl.hpp"
#include "engine/scene/EntitySystem.hpp"
#include "platform/files/ImageIO.hpp"
#include "util/files/JsonFile.hpp"

namespace Lens::Internal {

    namespace {

        using Json = nlohmann::json;

        // Every error message starts with the file name, so the user knows where to look.
        struct Reader {
            std::filesystem::path path;

            [[noreturn]] void fail(const std::string& message) const
            {
                throw std::runtime_error("Scene file " + path.string() + ": " + message);
            }

            Vec3 vec3(const Json& value, const std::string& what) const
            {
                if (value.is_number()) { // a single number means "the same on all three axes" (handy for scale)
                    const float v = value.get<float>();
                    return Vec3{v, v, v};
                }
                if (!value.is_array() || value.size() != 3) fail(what + " must be [x, y, z]");
                return Vec3{value[0].get<float>(), value[1].get<float>(), value[2].get<float>()};
            }

            TextureWrap wrapMode(const std::string& name) const
            {
                if (name == "repeat") { return TextureWrap::Repeat; }
                if (name == "clamp") { return TextureWrap::Clamp; }
                if (name == "mirror") { return TextureWrap::Mirror; }
                fail("unknown wrap '" + name + "' (use \"repeat\", \"clamp\" or \"mirror\")");
            }

            // How a material's texture is sampled. Every key is optional; see TextureOptions for the defaults.
            TextureOptions textureOptions(const Json& material) const
            {
                TextureOptions options;
                if (material.contains("mipmaps")) options.mipmaps = material["mipmaps"].get<bool>();
                if (material.contains("filter")) {
                    const std::string filter = material["filter"].get<std::string>();
                    if (filter == "nearest") options.filter = TextureFilter::Nearest;
                    else if (filter == "linear") options.filter = TextureFilter::Linear;
                    else fail("unknown filter '" + filter + "' (use \"nearest\" or \"linear\")");
                }
                if (material.contains("wrap")) {
                    const Json& wrap = material["wrap"];
                    if (wrap.is_string()) { // one name for both directions
                        options.wrapU = options.wrapV = wrapMode(wrap.get<std::string>());
                    } else if (wrap.is_array() && wrap.size() == 2) {
                        options.wrapU = wrapMode(wrap[0].get<std::string>());
                        options.wrapV = wrapMode(wrap[1].get<std::string>());
                    } else {
                        fail("wrap must be a name or [horizontal, vertical]");
                    }
                }
                if (material.contains("anisotropy")) {
                    options.anisotropy = material["anisotropy"].get<float>();
                    if (options.anisotropy < 1.0f) fail("anisotropy must be at least 1 (1 means off)");
                }
                return options;
            }

            // A colour of a light: [red, green, blue], linear light values (1 is full brightness; more is allowed).
            Color lightColor(const Json& value, const std::string& what) const
            {
                if (!value.is_array() || value.size() != 3 || !value[0].is_number() || !value[1].is_number() || !value[2].is_number()) {
                    fail(what + " must be [red, green, blue]");
                }
                return Color{value[0].get<float>(), value[1].get<float>(), value[2].get<float>()};
            }

            float nonNegative(const Json& json, const char* key, float fallback, const std::string& what) const
            {
                if (!json.contains(key)) { return fallback; }
                const float value = json[key].get<float>();
                if (value < 0.0f) fail(what + " " + key + " must not be negative");
                return value;
            }

            Transform transform(const Json& entity) const
            {
                Transform result;
                if (!entity.contains("transform")) { return result; }
                const Json& json = entity["transform"];
                if (json.contains("position")) result.position = vec3(json["position"], "position");
                if (json.contains("rotation")) {
                    // Euler angles in degrees, applied as X, then Y, then Z.
                    const Vec3 degrees = vec3(json["rotation"], "rotation");
                    result.rotation = Quat::fromEuler(Angle::degrees(degrees.x), Angle::degrees(degrees.y), Angle::degrees(degrees.z));
                }
                if (json.contains("scale")) result.scale = vec3(json["scale"], "scale");
                return result;
            }
        };

        // Reads the entries of a scene file into the scene and the assets, one function for each kind of entry. `reader.fail` says what is wrong and where.
        struct SceneReader {
            const Reader reader;
            const std::filesystem::path directory; // what the file names in the scene file are relative to
            SceneImpl& scene;
            AssetsImpl& assets;
            const EntityTypeRegistry& types;

            // The keys of an entity entry that the engine reads itself. There is one list of them, here: reading an entry and telling the engine's keys from the settings
            // of the entity's object both use it, so a new kind of part is one more row and cannot be mistaken for a setting.
            struct PartKey {
                const char* name;
                ComponentKind kind;
                void (SceneReader::*read)(EntityId, const Json& value) const;
            };
            static const std::array<PartKey, 9>& partKeys()
            {
                static const std::array<PartKey, 9> keys{{{"camera", ComponentKind::Camera, &SceneReader::readCamera},
                                                          {"light", ComponentKind::DirectionalLight, &SceneReader::readLight},
                                                          {"pointLight", ComponentKind::PointLight, &SceneReader::readPointLight},
                                                          {"spotLight", ComponentKind::SpotLight, &SceneReader::readSpotLight},
                                                          {"lightProbeVolume", ComponentKind::LightProbeVolume, &SceneReader::readLightProbeVolume},
                                                          {"collider", ComponentKind::Collider, &SceneReader::readCollider},
                                                          {"rigidBody", ComponentKind::RigidBody, &SceneReader::readRigidBody},
                                                          {"audioSource", ComponentKind::AudioSource, &SceneReader::readAudioSource},
                                                          {"particleEmitter", ComponentKind::ParticleEmitter, &SceneReader::readParticleEmitter}}};
                return keys;
            }
            // The other keys the engine reads itself: what the entity is called, where it is, what it is drawn with, and which behaviour it has.
            static bool isEngineKey(const std::string& key)
            {
                static const char* const others[] = {"name", "type", "parent", "transform", "mesh", "material"};
                return std::find(std::begin(others), std::end(others), key) != std::end(others) ||
                       std::any_of(partKeys().begin(), partKeys().end(), [&](const PartKey& part) { return key == part.name; });
            }

            // Returns how many entities were made.
            size_t read(const Json& root) const
            {
                size_t created = 0;
                if (root.contains("ambient")) scene.setAmbient(reader.lightColor(root["ambient"], "ambient"));
                if (root.contains("fog")) readFog(root["fog"]);
                if (root.contains("environment")) readEnvironment(root["environment"]);
                for (const Json& material : root.value("materials", Json::array())) readMaterial(material);
                for (const Json& sound : root.value("sounds", Json::array())) readSound(sound);
                for (const Json& placement : root.value("models", Json::array())) created += readModel(placement);
                for (const Json& entity : root.value("entities", Json::array())) {
                    static_cast<void>(readEntity(entity));
                    ++created;
                }
                return created;
            }

            // The sky around the scene (opt-in): either made from colours ("sky", every key optional) or a picture of it ("file", an equirectangular
            // .hdr next to the scene file, and "intensity").
            void readEnvironment(const Json& json) const
            {
                if (!json.is_object()) reader.fail("environment must be an object with \"sky\" or \"file\"");
                if (json.contains("sky") == json.contains("file")) reader.fail("environment needs one of \"sky\" (colours) and \"file\" (a picture)");
                if (json.contains("sky")) {
                    const Json& sky = json["sky"];
                    SkyDesc desc;
                    if (sky.contains("zenith")) desc.zenith = reader.lightColor(sky["zenith"], "environment zenith");
                    if (sky.contains("horizon")) desc.horizon = reader.lightColor(sky["horizon"], "environment horizon");
                    if (sky.contains("ground")) desc.ground = reader.lightColor(sky["ground"], "environment ground");
                    if (sky.contains("sunDirection")) desc.sunDirection = reader.vec3(sky["sunDirection"], "environment sunDirection");
                    if (sky.contains("sunGlow")) desc.sunGlow = reader.lightColor(sky["sunGlow"], "environment sunGlow");
                    desc.sunGlowStrength = reader.nonNegative(sky, "sunGlowStrength", desc.sunGlowStrength, "environment");
                    desc.intensity = reader.nonNegative(sky, "intensity", desc.intensity, "environment");
                    scene.setEnvironment(assets.addSkyEnvironment(desc));
                } else {
                    const float intensity = reader.nonNegative(json, "intensity", 1.0f, "environment");
                    scene.setEnvironment(assets.environmentFromFile(directory / json["file"].get<std::string>(), intensity, {}));
                }
            }

            void readMaterial(const Json& material) const
            {
                const std::string name = material.at("name").get<std::string>();
                const TextureOptions options = reader.textureOptions(material);

                // Every key is optional. The pictures: "image" is the base colour (sRGB); the others are data (linear).
                MaterialDesc desc;
                std::vector<TextureHandle> loaded; // the references this function holds; the material gets its own
                const auto release = scopeExit([&] { for (const TextureHandle texture : loaded) assets.dropTexture(texture); });
                const auto picture = [&](const char* key, ColorSpace space) {
                    if (!material.contains(key)) return TextureHandle{};
                    loaded.push_back(assets.textureFromFile(directory / material[key].get<std::string>(), space, {}, options));
                    return loaded.back();
                };
                desc.baseColorTexture = picture("image", ColorSpace::Srgb);
                desc.metallicRoughnessTexture = picture("metallicRoughness", ColorSpace::Linear);
                desc.normalTexture = picture("normal", ColorSpace::Linear);
                desc.emissiveTexture = picture("emissiveImage", ColorSpace::Srgb);
                desc.occlusionTexture = picture("occlusion", ColorSpace::Linear);
                if (material.contains("baseColor")) {
                    const Json& color = material["baseColor"];
                    if (!color.is_array() || (color.size() != 3 && color.size() != 4)) reader.fail("material baseColor must be [red, green, blue] or [red, green, blue, alpha]");
                    desc.baseColor = {color[0].get<float>(), color[1].get<float>(), color[2].get<float>(), color.size() == 4 ? color[3].get<float>() : 1.0f};
                }
                if (material.contains("emissive")) desc.emissive = reader.lightColor(material["emissive"], "material emissive");
                desc.metallic = material.value("metallic", desc.metallic);
                desc.roughness = material.value("roughness", desc.roughness);
                desc.normalScale = material.value("normalScale", desc.normalScale);
                desc.occlusionStrength = material.value("occlusionStrength", desc.occlusionStrength);
                desc.alphaCutoff = material.value("alphaCutoff", desc.alphaCutoff);
                desc.doubleSided = material.value("doubleSided", desc.doubleSided);
                if (material.contains("alphaMode")) {
                    const std::string mode = material["alphaMode"].get<std::string>();
                    if (mode == "opaque") desc.alphaMode = AlphaMode::Opaque;
                    else if (mode == "mask") desc.alphaMode = AlphaMode::Mask;
                    else if (mode == "blend") desc.alphaMode = AlphaMode::Blend;
                    else reader.fail("unknown alphaMode '" + mode + "' (use \"opaque\", \"mask\" or \"blend\")");
                }
                assets.addMaterial(desc, name);
            }

            // A model file, placed in the scene under a root entity (named by "name", or after the file); returns how many entities that made.
            size_t readModel(const Json& placement) const
            {
                const ModelHandle model = assets.modelFromFile(directory / placement.at("file").get<std::string>());
                const std::string name = placement.value("name", std::string{});
                return scene.instantiate(model, reader.transform(placement), name.empty() ? nullptr : name.c_str(), nullptr, 0);
            }

            // An entity: a name, a place, and whichever of mesh, camera, lights and behaviour the entry has. Returns the entity made.
            EntityId readEntity(const Json& json) const
            {
                const std::string name = json.value("name", std::string{});
                const EntityId entity = scene.createEntity(name.c_str());
                try {
                    fillEntity(entity, name, json);
                } catch (...) {
                    scene.destroy(entity); // an entry that is refused leaves no half-made entity behind
                    throw;
                }
                return entity;
            }

            void fillEntity(EntityId entity, const std::string& name, const Json& json) const
            {
                scene.transform(entity) = reader.transform(json);
                if (json.contains("parent")) readParent(entity, name, json["parent"]);

                if (json.contains("mesh")) readMesh(entity, json);
                for (const PartKey& part : partKeys()) {
                    if (json.contains(part.name)) (this->*part.read)(entity, json[part.name]);
                }
                if (json.contains("scripts")) reader.fail("entity '" + name + "' has \"scripts\": scripts are gone, give the entity a \"type\" instead (see docs/entities.md)");
                if (json.contains("type")) readBehaviour(entity, json);
            }

            // Puts the entity under the entity of that name: one made earlier in the file, or an entity of a model placed in it. The entity's
            // "transform" is then relative to the parent.
            void readParent(EntityId entity, const std::string& name, const Json& value) const
            {
                if (!value.is_string()) reader.fail("entity '" + name + "' has a parent that is not a name");
                const std::string parentName = value.get<std::string>();
                const EntityId parent = scene.find(parentName.c_str());
                if (parent.isNull()) reader.fail("entity '" + name + "' has the parent '" + parentName + "', which is not defined before it (models come first, then the entities in order)");
                if (!scene.setParent(entity, parent, false)) reader.fail(lastError());
            }

            void readMesh(EntityId entity, const Json& json) const
            {
                const std::string meshName = json["mesh"].get<std::string>();
                const MeshHandle mesh = assets.findMesh(meshName.c_str());
                if (!mesh.valid()) reader.fail("unknown mesh '" + meshName + "'");
                MaterialHandle material;
                if (json.contains("material")) {
                    const std::string materialName = json["material"].get<std::string>();
                    material = assets.findMaterial(materialName.c_str());
                    if (!material.valid()) reader.fail("unknown material '" + materialName + "'");
                }
                scene.setMesh(entity, mesh, material);
            }

            void readCamera(EntityId entity, const Json& settings) const
            {
                CameraSettings camera;
                camera.fovY = Angle::degrees(settings.value("fov", camera.fovY.degrees())); // written in degrees in the file
                camera.nearPlane = settings.value("near", camera.nearPlane);
                camera.farPlane = settings.value("far", camera.farPlane);
                scene.setCamera(entity, camera);
                if (settings.value("active", true)) scene.setActiveCamera(entity);
            }

            void readLight(EntityId entity, const Json& settings) const
            {
                DirectionalLight light;
                if (settings.contains("direction")) light.direction = reader.vec3(settings["direction"], "light direction");
                if (settings.contains("color")) light.color = reader.lightColor(settings["color"], "light color");
                light.intensity = reader.nonNegative(settings, "intensity", light.intensity, "light");
                scene.setLight(entity, light);
            }

            // A box of light probes: "size" ([x, y, z] metres), "count" ([x, y, z] probes along each axis, at least 2, at most 4096 together) and "intensity".
            void readLightProbeVolume(EntityId entity, const Json& settings) const
            {
                if (!settings.is_object()) reader.fail("lightProbeVolume must be an object");
                LightProbeVolume volume;
                if (settings.contains("size")) volume.size = reader.vec3(settings["size"], "lightProbeVolume size");
                if (!(volume.size.x > 0.0f && volume.size.y > 0.0f && volume.size.z > 0.0f)) reader.fail("lightProbeVolume size must be more than 0 on every axis");
                if (settings.contains("count")) {
                    const Json& count = settings["count"];
                    if (!count.is_array() || count.size() != 3) reader.fail("lightProbeVolume count must be [x, y, z]");
                    uint32_t values[3];
                    for (size_t i = 0; i < 3; ++i) {
                        if (!count[i].is_number_integer() || count[i].get<int64_t>() < 2 || count[i].get<int64_t>() > maxLightProbes) reader.fail("lightProbeVolume count must be whole numbers, at least 2");
                        values[i] = static_cast<uint32_t>(count[i].get<int64_t>());
                    }
                    volume.countX = values[0];
                    volume.countY = values[1];
                    volume.countZ = values[2];
                }
                if (static_cast<uint64_t>(volume.countX) * volume.countY * volume.countZ > maxLightProbes) reader.fail("lightProbeVolume has more than " + std::to_string(maxLightProbes) + " probes");
                volume.intensity = reader.nonNegative(settings, "intensity", volume.intensity, "lightProbeVolume");
                scene.setLightProbeVolume(entity, volume);
            }

            // A light in a cone: "color", "intensity", "radius", "innerAngle" and "outerAngle" (degrees, the half angles of the cone: the inner one is full light, at the outer one it is gone).
            void readSpotLight(EntityId entity, const Json& settings) const
            {
                SpotLight light;
                if (settings.contains("color")) light.color = reader.lightColor(settings["color"], "spotLight color");
                light.intensity = reader.nonNegative(settings, "intensity", light.intensity, "spotLight");
                light.radius = reader.nonNegative(settings, "radius", light.radius, "spotLight");
                light.innerAngle = reader.nonNegative(settings, "innerAngle", light.innerAngle, "spotLight");
                light.outerAngle = reader.nonNegative(settings, "outerAngle", light.outerAngle, "spotLight");
                if (light.radius == 0.0f) reader.fail("spotLight radius must be more than 0");
                if (light.outerAngle <= 0.0f || light.outerAngle > 90.0f) reader.fail("spotLight outerAngle must be more than 0 and at most 90 degrees");
                if (light.innerAngle >= light.outerAngle) reader.fail("spotLight innerAngle must be less than outerAngle");
                scene.setSpotLight(entity, light);
            }

            void readPointLight(EntityId entity, const Json& settings) const
            {
                PointLight light;
                if (settings.contains("color")) light.color = reader.lightColor(settings["color"], "pointLight color");
                light.intensity = reader.nonNegative(settings, "intensity", light.intensity, "pointLight");
                light.radius = reader.nonNegative(settings, "radius", light.radius, "pointLight");
                if (light.radius == 0.0f) reader.fail("pointLight radius must be more than 0");
                scene.setPointLight(entity, light);
            }

            // The shape things can touch: "shape" (box, sphere or capsule), "size" (a number, or [x, y, z]; see Collider for what each shape takes), "offset", "trigger", and
            // "layer" and "mask" as whole numbers (bits).
            void readCollider(EntityId entity, const Json& settings) const
            {
                if (!settings.is_object()) reader.fail("collider must be an object (shape, size, offset, trigger, layer, mask)");
                Collider collider;
                if (settings.contains("shape")) {
                    const std::string name = settings["shape"].is_string() ? settings["shape"].get<std::string>() : std::string{};
                    const std::optional<ColliderShape> shape = valueOf<ColliderShape>(name);
                    if (!shape) reader.fail("unknown collider shape '" + name + "' (use " + choicesOf<ColliderShape>(true) + ")");
                    collider.shape = *shape;
                }
                if (settings.contains("size")) {
                    collider.size = reader.vec3(settings["size"], "collider size");
                    if (collider.size.x < 0.0f || collider.size.y < 0.0f || collider.size.z < 0.0f) reader.fail("collider size must not be negative");
                }
                if (settings.contains("offset")) collider.offset = reader.vec3(settings["offset"], "collider offset");
                if (settings.contains("trigger")) {
                    if (!settings["trigger"].is_boolean()) reader.fail("collider trigger must be true or false");
                    collider.trigger = settings["trigger"].get<bool>();
                }
                for (const char* key : {"layer", "mask"}) {
                    if (!settings.contains(key)) continue;
                    if (!settings[key].is_number_unsigned()) reader.fail(std::string("collider ") + key + " must be a whole number that is not negative (bits: 1, 2, 4, ...)");
                    (std::string(key) == "layer" ? collider.layer : collider.mask) = settings[key].get<uint32_t>();
                }
                scene.setCollider(entity, collider);
            }

            // The simulation of the entity: "type" (static, dynamic or kinematic), "mass", "friction", "restitution", "linearDamping", "angularDamping", "gravityScale",
            // "lockRotation" and "continuous". The entity needs a "collider" for its shape.
            void readRigidBody(EntityId entity, const Json& settings) const
            {
                if (!settings.is_object()) reader.fail("rigidBody must be an object (type, mass, friction, ...)");
                RigidBody body;
                if (settings.contains("type")) {
                    const std::string name = settings["type"].is_string() ? settings["type"].get<std::string>() : std::string{};
                    const std::optional<BodyType> type = valueOf<BodyType>(name);
                    if (!type) reader.fail("unknown rigidBody type '" + name + "' (use " + choicesOf<BodyType>(true) + ")");
                    body.type = *type;
                }
                body.mass = reader.nonNegative(settings, "mass", body.mass, "rigidBody");
                if (body.type == BodyType::Dynamic && body.mass == 0.0f) reader.fail("rigidBody mass of a dynamic body must be more than 0");
                body.friction = reader.nonNegative(settings, "friction", body.friction, "rigidBody");
                body.restitution = reader.nonNegative(settings, "restitution", body.restitution, "rigidBody");
                body.linearDamping = reader.nonNegative(settings, "linearDamping", body.linearDamping, "rigidBody");
                body.angularDamping = reader.nonNegative(settings, "angularDamping", body.angularDamping, "rigidBody");
                if (settings.contains("gravityScale")) {
                    if (!settings["gravityScale"].is_number()) reader.fail("rigidBody gravityScale must be a number");
                    body.gravityScale = settings["gravityScale"].get<float>();
                }
                for (const char* key : {"lockRotation", "continuous"}) {
                    if (!settings.contains(key)) continue;
                    if (!settings[key].is_boolean()) reader.fail(std::string("rigidBody ") + key + " must be true or false");
                    (std::string(key) == "lockRotation" ? body.lockRotation : body.continuous) = settings[key].get<bool>();
                }
                scene.setRigidBody(entity, body);
            }

            // A sound the entities can name: "name", "file" (next to the scene file) and "stream" (true to read it as it plays, for music).
            void readSound(const Json& sound) const
            {
                if (!sound.is_object() || !sound.contains("name") || !sound.contains("file") || !sound["name"].is_string() || !sound["file"].is_string()) {
                    reader.fail("a sound needs a \"name\" and a \"file\"");
                }
                SoundOptions options;
                if (sound.contains("stream")) {
                    if (!sound["stream"].is_boolean()) reader.fail("sound stream must be true or false");
                    options.stream = sound["stream"].get<bool>();
                }
                const SoundHandle handle = assets.soundFromFile(directory / sound["file"].get<std::string>(), sound["name"].get<std::string>(), options);
                static_cast<void>(handle); // the scene file keeps its reference, as for materials: the assets know it by its name
            }

            // The sound the entity makes: "sound" (the name of one of the file's "sounds", or loaded by the game), "volume", "pitch", "loop", "playOnStart",
            // "spatial", "bus" (effects or music), "minDistance" and "maxDistance".
            void readAudioSource(EntityId entity, const Json& settings) const
            {
                if (!settings.is_object() || !settings.contains("sound") || !settings["sound"].is_string()) {
                    reader.fail("audioSource must be an object with the \"sound\" it plays (by name)");
                }
                AudioSource source;
                const std::string soundName = settings["sound"].get<std::string>();
                source.sound = assets.findSound(soundName.c_str());
                if (!source.sound.valid()) reader.fail("unknown sound '" + soundName + "'");
                source.volume = reader.nonNegative(settings, "volume", source.volume, "audioSource");
                source.pitch = reader.nonNegative(settings, "pitch", source.pitch, "audioSource");
                if (source.pitch == 0.0f) reader.fail("audioSource pitch must be more than 0");
                source.minDistance = reader.nonNegative(settings, "minDistance", source.minDistance, "audioSource");
                source.maxDistance = reader.nonNegative(settings, "maxDistance", source.maxDistance, "audioSource");
                if (source.maxDistance < source.minDistance) reader.fail("audioSource maxDistance must not be less than minDistance");
                for (const char* key : {"loop", "playOnStart", "spatial"}) {
                    if (!settings.contains(key)) continue;
                    if (!settings[key].is_boolean()) reader.fail(std::string("audioSource ") + key + " must be true or false");
                    const bool value = settings[key].get<bool>();
                    const std::string name = key;
                    (name == "loop" ? source.loop : name == "playOnStart" ? source.playOnStart : source.spatial) = value;
                }
                if (settings.contains("bus")) {
                    const std::string name = settings["bus"].is_string() ? settings["bus"].get<std::string>() : std::string{};
                    const std::optional<AudioBus> bus = valueOf<AudioBus>(name);
                    if (!bus) reader.fail("unknown audioSource bus '" + name + "' (use " + choicesOf<AudioBus>(true) + ")");
                    source.bus = *bus;
                }
                scene.setAudioSource(entity, source);
            }

            // The fog of the scene: "color" ([r, g, b], linear light), "density", "start" and "heightFalloff" (see Fog).
            void readFog(const Json& settings) const
            {
                if (!settings.is_object()) reader.fail("fog must be an object");
                Fog fog;
                if (settings.contains("color")) fog.color = reader.lightColor(settings["color"], "fog color");
                fog.density = reader.nonNegative(settings, "density", fog.density, "fog");
                fog.start = reader.nonNegative(settings, "start", fog.start, "fog");
                fog.heightFalloff = reader.nonNegative(settings, "heightFalloff", fog.heightFalloff, "fog");
                scene.setFog(fog);
            }

            // The stream of particles the entity makes: "emitting", "rate", "duration", "maxParticles", "lifetime" ([min, max] or one number), "speed" ([min, max] or one number), "spread", "acceleration" ([x, y, z]),
            // "drag", "size" ([start, end]), "colorStart" and "colorEnd" ([r, g, b] or [r, g, b, a], linear light), "blend" (additive or alpha) and "seed".
            void readParticleEmitter(EntityId entity, const Json& settings) const
            {
                if (!settings.is_object()) reader.fail("particleEmitter must be an object");
                ParticleEmitter emitter;
                if (settings.contains("emitting")) {
                    if (!settings["emitting"].is_boolean()) reader.fail("particleEmitter emitting must be true or false");
                    emitter.emitting = settings["emitting"].get<bool>();
                }
                emitter.rate = reader.nonNegative(settings, "rate", emitter.rate, "particleEmitter");
                emitter.duration = reader.nonNegative(settings, "duration", emitter.duration, "particleEmitter");
                emitter.spread = reader.nonNegative(settings, "spread", emitter.spread, "particleEmitter");
                emitter.drag = reader.nonNegative(settings, "drag", emitter.drag, "particleEmitter");
                if (settings.contains("maxParticles")) {
                    if (!settings["maxParticles"].is_number_integer() || settings["maxParticles"].get<int64_t>() < 1 || settings["maxParticles"].get<int64_t>() > maxParticlesPerEmitter) {
                        reader.fail("particleEmitter maxParticles must be a whole number from 1 to " + std::to_string(maxParticlesPerEmitter));
                    }
                    emitter.maxParticles = static_cast<uint32_t>(settings["maxParticles"].get<int64_t>());
                }
                if (settings.contains("seed")) {
                    if (!settings["seed"].is_number_unsigned()) reader.fail("particleEmitter seed must be a whole number, 0 or more");
                    emitter.seed = static_cast<uint32_t>(settings["seed"].get<uint64_t>());
                }
                readRange(settings, "lifetime", emitter.lifetimeMin, emitter.lifetimeMax);
                readRange(settings, "speed", emitter.speedMin, emitter.speedMax);
                if (emitter.lifetimeMax <= 0.0f) reader.fail("particleEmitter lifetime must be more than 0");
                if (settings.contains("size")) {
                    const Json& size = settings["size"];
                    if (size.is_number()) {
                        emitter.sizeStart = emitter.sizeEnd = size.get<float>();
                    } else if (size.is_array() && size.size() == 2 && size[0].is_number() && size[1].is_number()) {
                        emitter.sizeStart = size[0].get<float>();
                        emitter.sizeEnd = size[1].get<float>();
                    } else {
                        reader.fail("particleEmitter size must be a number or [start, end]");
                    }
                    if (emitter.sizeStart < 0.0f || emitter.sizeEnd < 0.0f) reader.fail("particleEmitter size must not be negative");
                }
                if (settings.contains("acceleration")) emitter.acceleration = reader.vec3(settings["acceleration"], "particleEmitter acceleration");
                if (settings.contains("colorStart")) emitter.colorStart = particleColor(settings["colorStart"], "colorStart");
                if (settings.contains("colorEnd")) emitter.colorEnd = particleColor(settings["colorEnd"], "colorEnd");
                if (settings.contains("blend")) {
                    const std::string name = settings["blend"].is_string() ? settings["blend"].get<std::string>() : std::string{};
                    const std::optional<ParticleBlend> blend = valueOf<ParticleBlend>(name);
                    if (!blend) reader.fail("unknown particleEmitter blend '" + name + "' (use " + choicesOf<ParticleBlend>(true) + ")");
                    emitter.blend = *blend;
                }
                scene.setParticleEmitter(entity, emitter);
            }

            // "name": a number (both ends the same) or [min, max].
            void readRange(const Json& settings, const char* name, float& low, float& high) const
            {
                if (!settings.contains(name)) return;
                const Json& value = settings[name];
                if (value.is_number()) {
                    low = high = value.get<float>();
                } else if (value.is_array() && value.size() == 2 && value[0].is_number() && value[1].is_number()) {
                    low = value[0].get<float>();
                    high = value[1].get<float>();
                } else {
                    reader.fail(std::string("particleEmitter ") + name + " must be a number or [min, max]");
                }
                if (low < 0.0f || high < low) reader.fail(std::string("particleEmitter ") + name + " must not be negative, and the least must not be more than the most");
            }

            // [r, g, b] or [r, g, b, a]: linear light that may be more than 1 (a glow), and an opacity from 0 to 1.
            Color particleColor(const Json& value, const char* name) const
            {
                if (!value.is_array() || (value.size() != 3 && value.size() != 4)) reader.fail(std::string("particleEmitter ") + name + " must be [r, g, b] or [r, g, b, a]");
                float channel[4] = {0.0f, 0.0f, 0.0f, 1.0f};
                for (size_t i = 0; i < value.size(); ++i) {
                    if (!value[i].is_number() || value[i].get<float>() < 0.0f) reader.fail(std::string("particleEmitter ") + name + " must be numbers, 0 or more");
                    channel[i] = value[i].get<float>();
                }
                return {channel[0], channel[1], channel[2], std::min(channel[3], 1.0f)};
            }

            // The settings of an entity's object: every key of its entry that is not one the engine reads itself.
            PropertiesImpl settingsOf(const Json& json) const
            {
                PropertiesImpl params;
                for (const auto& [key, value] : json.items()) {
                    if (isEngineKey(key)) continue;
                    if (value.is_number()) params.set(key, value.get<double>());
                    else if (value.is_string()) params.set(key, value.get<std::string>());
                    else if (value.is_array() && value.size() == 3) params.set(key, reader.vec3(value, key));
                    else reader.fail("setting '" + key + "' must be a number, a string or [x, y, z]");
                }
                return params;
            }

            // The object that gives the entity its behaviour: made from the registered type of the entry, with the rest of the entry as its settings.
            void readBehaviour(EntityId entity, const Json& json) const
            {
                const std::string type = json["type"].get<std::string>();
                try {
                    const PropertiesImpl properties = settingsOf(json);
                    Entity* object = types.create(type, properties);
                    scene.attach(entity, object, type);
                } catch (const std::out_of_range& error) {
                    reader.fail(error.what());
                }
            }
        };

        // The keys of an entry that a patch may not change: they say which entity it is.
        constexpr const char* fixedKeys[] = {"name", "parent", "type"};

        // Reads the parts of an entry that has the keys of `patch` into the entity, through the readers of a scene file. A part whose member is gone from the merged entry is taken away.
        void applyParts(const SceneReader& reader, const Json& patch, const Json& merged, EntityId entity, SceneImpl& scene)
        {
            if (patch.contains("transform")) scene.transform(entity) = reader.reader.transform(merged);
            if (patch.contains("mesh") || patch.contains("material")) {
                if (merged.contains("mesh")) reader.readMesh(entity, merged);
                else scene.dropComponent(entity, ComponentKind::MeshRenderer);
            }
            for (const SceneReader::PartKey& part : SceneReader::partKeys()) {
                if (!patch.contains(part.name)) continue;
                if (merged.contains(part.name)) (reader.*part.read)(entity, merged[part.name]);
                else scene.dropComponent(entity, part.kind);
            }
        }

    } // namespace

    EntityId spawnEntity(const Json& entry, SceneImpl& scene, AssetsImpl& assets, const EntityTypeRegistry& types)
    {
        const Reader reader{"(an entity given to the engine)"};
        try {
            const SceneReader entries{reader, std::filesystem::path{}, scene, assets, types};
            return entries.readEntity(entry);
        } catch (const Json::exception& error) {
            reader.fail(std::string("has a problem: ") + error.what());
        }
    }

    void patchEntity(const Json& patch, EntityId entity, SceneImpl& scene, AssetsImpl& assets, const EntityTypeRegistry& types)
    {
        const Reader reader{"(a change to an entity)"};
        if (!patch.is_object()) reader.fail("a change must be an object: the members to change");
        for (const char* key : fixedKeys) {
            if (patch.contains(key)) reader.fail(std::string("\"") + key + "\" cannot be changed: it says which entity this is");
        }
        for (const auto& [key, value] : patch.items()) {
            static_cast<void>(value);
            if (!SceneReader::isEngineKey(key)) reader.fail("\"" + key + "\" is not a part of an entity (name, parent, transform, mesh, material, camera, light, pointLight, spotLight, lightProbeVolume, collider, rigidBody, audioSource, particleEmitter)");
        }
        Json merged = entityToJson(scene, assets, entity).json;
        merged.merge_patch(patch);
        try {
            const SceneReader entries{reader, std::filesystem::path{}, scene, assets, types};
            // First on an entity made for the purpose, so that a patch that is refused changes nothing; then on the real one.
            const EntityId trial = scene.createEntity("(trial)");
            const auto discard = scopeExit([&] { scene.destroy(trial); });
            Json trialPatch = patch;
            Json trialEntry = merged;
            for (Json* json : {&trialPatch, &trialEntry}) {
                if (json->contains("camera") && (*json)["camera"].is_object()) (*json)["camera"]["active"] = false; // the trial must not take the view from the real camera
            }
            applyParts(entries, trialPatch, trialEntry, trial, scene);
            applyParts(entries, patch, merged, entity, scene);
        } catch (const Json::exception& error) {
            reader.fail(std::string("has a problem: ") + error.what());
        }
    }

    size_t loadSceneFile(const std::filesystem::path& path, SceneImpl& scene, AssetsImpl& assets, const EntityTypeRegistry& types)
    {
        const Reader reader{path};
        const Json root = readJsonFile(path, [&](const std::string& problem) { reader.fail(problem); });
        size_t created = 0;
        try {
            created = SceneReader{reader, path.parent_path(), scene, assets, types}.read(root);
        } catch (const Json::exception& error) {
            reader.fail(std::string("has a problem: ") + error.what());
        }
        LENS_LOG(info, "Scene file {} loaded: {} entities", path.string(), created);
        return created;
    }

} // Lens::Internal

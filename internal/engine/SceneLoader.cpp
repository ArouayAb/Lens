#include "engine/SceneLoader.hpp"
#include "util/Log.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include "engine/AssetsImpl.hpp"
#include "engine/SceneImpl.hpp"
#include "engine/EntitySystem.hpp"
#include "platform/ImageIO.hpp"

namespace Lens::Internal {

    namespace {

        using Json = nlohmann::json;

        // Every error message starts with the file name, so the user knows where to look.
        struct Reader {
            std::filesystem::path path;

            [[noreturn]] void fail(const std::string& message) const
            {
                LENS_LOG_BEGIN(debug, "Reader::fail", message);
                throw std::runtime_error("Scene file " + path.string() + ": " + message);
            }

            Vec3 vec3(const Json& value, const std::string& what) const
            {
                LENS_LOG_BEGIN(debug, "Reader::vec3", value, what);
                if (value.is_number()) { // a single number means "the same on all three axes" (handy for scale)
                    const float v = value.get<float>();
                    LENS_RETURN(debug, "Reader::vec3", Vec3{v, v, v});
                }
                if (!value.is_array() || value.size() != 3) fail(what + " must be [x, y, z]");
                LENS_RETURN(debug, "Reader::vec3", Vec3{value[0].get<float>(), value[1].get<float>(), value[2].get<float>()});
            }

            TextureWrap wrapMode(const std::string& name) const
            {
                LENS_LOG_BEGIN(debug, "Reader::wrapMode", name);
                if (name == "repeat") { LENS_LOG_END(debug, "Reader::wrapMode", TextureWrap::Repeat); return TextureWrap::Repeat; }
                if (name == "clamp") { LENS_LOG_END(debug, "Reader::wrapMode", TextureWrap::Clamp); return TextureWrap::Clamp; }
                if (name == "mirror") { LENS_LOG_END(debug, "Reader::wrapMode", TextureWrap::Mirror); return TextureWrap::Mirror; }
                fail("unknown wrap '" + name + "' (use \"repeat\", \"clamp\" or \"mirror\")");
            }

            // How a material's texture is sampled. Every key is optional; see TextureOptions for the defaults.
            TextureOptions textureOptions(const Json& material) const
            {
                LENS_LOG_BEGIN(debug, "Reader::textureOptions", material);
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
                { LENS_LOG_END(debug, "Reader::textureOptions", options); return options; }
            }

            // A colour of a light: [red, green, blue], linear light values (1 is full brightness; more is allowed).
            Color lightColor(const Json& value, const std::string& what) const
            {
                LENS_LOG_BEGIN(debug, "Reader::lightColor", value, what);
                if (!value.is_array() || value.size() != 3 || !value[0].is_number() || !value[1].is_number() || !value[2].is_number()) {
                    fail(what + " must be [red, green, blue]");
                }
                LENS_RETURN(debug, "Reader::lightColor", Color{value[0].get<float>(), value[1].get<float>(), value[2].get<float>()});
            }

            float nonNegative(const Json& json, const char* key, float fallback, const std::string& what) const
            {
                LENS_LOG_BEGIN(debug, "Reader::nonNegative", json, key, fallback, what);
                if (!json.contains(key)) { LENS_LOG_END(debug, "Reader::nonNegative", fallback); return fallback; }
                const float value = json[key].get<float>();
                if (value < 0.0f) fail(what + " " + key + " must not be negative");
                { LENS_LOG_END(debug, "Reader::nonNegative", value); return value; }
            }

            Transform transform(const Json& entity) const
            {
                LENS_LOG_BEGIN(debug, "Reader::transform", entity);
                Transform result;
                if (!entity.contains("transform")) { LENS_LOG_END(debug, "Reader::transform", result); return result; }
                const Json& json = entity["transform"];
                if (json.contains("position")) result.position = vec3(json["position"], "position");
                if (json.contains("rotation")) {
                    // Euler angles in degrees, applied as X, then Y, then Z.
                    const Vec3 degrees = vec3(json["rotation"], "rotation");
                    result.rotation = Quat::fromEuler(Angle::degrees(degrees.x), Angle::degrees(degrees.y), Angle::degrees(degrees.z));
                }
                if (json.contains("scale")) result.scale = vec3(json["scale"], "scale");
                { LENS_LOG_END(debug, "Reader::transform", result); return result; }
            }
        };

        // The settings of an entity's object: every key of its entry that is not one the engine reads itself.
        PropertiesImpl toProperties(const Json& json, const Reader& reader)
        {
            LENS_LOG_BEGIN(debug, "toProperties", json, reader);
            static const char* const engineKeys[] = {"name", "type", "transform", "mesh", "material", "camera", "light", "pointLight"};
            PropertiesImpl params;
            for (const auto& [key, value] : json.items()) {
                if (std::find(std::begin(engineKeys), std::end(engineKeys), key) != std::end(engineKeys)) continue;
                if (value.is_number()) params.set(key, value.get<double>());
                else if (value.is_string()) params.set(key, value.get<std::string>());
                else if (value.is_array() && value.size() == 3) params.set(key, reader.vec3(value, key));
                else reader.fail("setting '" + key + "' must be a number, a string or [x, y, z]");
            }
            { LENS_LOG_END(debug, "toProperties", params); return params; }
        }

    } // namespace

    size_t loadSceneFile(const std::filesystem::path& path, SceneImpl& scene, AssetsImpl& assets, const EntityTypeRegistry& types)
    {
        LENS_LOG_BEGIN(info, "loadSceneFile", path, scene, assets, types);
        const Reader reader{path};

        std::ifstream file(path);
        if (!file) reader.fail("cannot be opened");
        Json root;
        try {
            root = Json::parse(file, nullptr, true, /*ignore_comments=*/true);
        } catch (const Json::parse_error& error) {
            reader.fail(std::string("is not valid JSON (") + error.what() + ")");
        }

        const std::filesystem::path directory = path.parent_path();
        size_t created = 0;

        try {
            if (root.contains("ambient")) scene.setAmbient(reader.lightColor(root["ambient"], "ambient"));

            // The sky around the scene (opt-in): either made from colours ("sky", every key optional) or a picture of it ("file", an equirectangular
            // .hdr next to the scene file, and "intensity").
            if (root.contains("environment")) {
                const Json& json = root["environment"];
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
                    scene.setEnvironment(assets.addEnvironment(loadHdrImage(directory / json["file"].get<std::string>()), intensity));
                }
            }

            for (const Json& material : root.value("materials", Json::array())) {
                const std::string name = material.at("name").get<std::string>();
                const TextureOptions options = reader.textureOptions(material);

                // Every key is optional. The pictures: "image" is the base colour (sRGB); the others are data (linear).
                MaterialDesc desc;
                const auto picture = [&](const char* key, ColorSpace space) {
                    if (!material.contains(key)) return TextureHandle{};
                    return assets.addTexture(loadImage(directory / material[key].get<std::string>()), space, {}, options);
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

            for (const Json& placement : root.value("models", Json::array())) {
                const ModelHandle model = assets.loadModel((directory / placement.at("file").get<std::string>()).string().c_str());
                if (!model.valid()) throw std::runtime_error("cannot load model " + placement.at("file").get<std::string>());
                created += scene.instantiate(model, reader.transform(placement), nullptr, 0);
            }

            for (const Json& json : root.value("entities", Json::array())) {
                const std::string name = json.value("name", std::string{});
                const EntityId entity = scene.createEntity(name.c_str());
                scene.transform(entity) = reader.transform(json);
                ++created;

                if (json.contains("mesh")) {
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

                if (json.contains("camera")) {
                    CameraSettings camera;
                    const Json& settings = json["camera"];
                    camera.fovY = Angle::degrees(settings.value("fov", camera.fovY.degrees())); // written in degrees in the file
                    camera.nearPlane = settings.value("near", camera.nearPlane);
                    camera.farPlane = settings.value("far", camera.farPlane);
                    scene.setCamera(entity, camera);
                    if (settings.value("active", true)) scene.setActiveCamera(entity);
                }

                if (json.contains("light")) {
                    DirectionalLight light;
                    const Json& settings = json["light"];
                    if (settings.contains("direction")) light.direction = reader.vec3(settings["direction"], "light direction");
                    if (settings.contains("color")) light.color = reader.lightColor(settings["color"], "light color");
                    light.intensity = reader.nonNegative(settings, "intensity", light.intensity, "light");
                    scene.setLight(entity, light);
                }

                if (json.contains("pointLight")) {
                    PointLight light;
                    const Json& settings = json["pointLight"];
                    if (settings.contains("color")) light.color = reader.lightColor(settings["color"], "pointLight color");
                    light.intensity = reader.nonNegative(settings, "intensity", light.intensity, "pointLight");
                    light.radius = reader.nonNegative(settings, "radius", light.radius, "pointLight");
                    if (light.radius == 0.0f) reader.fail("pointLight radius must be more than 0");
                    scene.setPointLight(entity, light);
                }

                if (json.contains("scripts")) reader.fail("entity '" + name + "' has \"scripts\": scripts are gone, give the entity a \"type\" instead (see docs/entities.md)");
                if (json.contains("type")) {
                    const std::string type = json["type"].get<std::string>();
                    try {
                        const PropertiesImpl properties = toProperties(json, reader);
                        Entity* object = types.create(type, properties);
                        scene.attach(entity, object, type);
                    } catch (const std::out_of_range& error) {
                        reader.fail(error.what());
                    }
                }
            }
        } catch (const Json::exception& error) {
            reader.fail(std::string("has a problem: ") + error.what());
        }
        { LENS_LOG_END(info, "loadSceneFile", created); return created; }
    }

} // Lens::Internal

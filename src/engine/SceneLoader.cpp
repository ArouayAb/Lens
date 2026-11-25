#include <lens/engine/SceneLoader.hpp>

#include <fstream>
#include <lens/platform/ImageIO.hpp>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace Lens::Engine {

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
                    return {v, v, v};
                }
                if (!value.is_array() || value.size() != 3) fail(what + " must be [x, y, z]");
                return {value[0].get<float>(), value[1].get<float>(), value[2].get<float>()};
            }

            Transform transform(const Json& entity) const
            {
                Transform result;
                if (!entity.contains("transform")) return result;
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

        ScriptParams toParams(const Json& json, const Reader& reader)
        {
            ScriptParams params;
            for (const auto& [key, value] : json.items()) {
                if (key == "type") continue;
                if (value.is_number()) params.set(key, value.get<double>());
                else if (value.is_string()) params.set(key, value.get<std::string>());
                else if (value.is_array() && value.size() == 3) params.set(key, reader.vec3(value, key));
                else reader.fail("script setting '" + key + "' must be a number, a string or [x, y, z]");
            }
            return params;
        }

    } // namespace

    size_t loadScene(const std::filesystem::path& path, Scene& scene, Assets& assets, const ScriptRegistry& scripts)
    {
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
            for (const Json& material : root.value("materials", Json::array())) {
                const std::string name = material.at("name").get<std::string>();
                assets.addMaterial(name, loadImage(directory / material.at("image").get<std::string>()));
            }

            for (const Json& placement : root.value("models", Json::array())) {
                const Model model = assets.loadModel(directory / placement.at("file").get<std::string>());
                const auto entities = scene.instantiate(model, reader.transform(placement));
                created += entities.size();
            }

            for (const Json& json : root.value("entities", Json::array())) {
                const Entity entity = scene.createEntity(json.value("name", std::string{}), reader.transform(json));
                ++created;

                if (json.contains("mesh")) {
                    const std::string meshName = json["mesh"].get<std::string>();
                    MeshRenderer renderer;
                    renderer.mesh = assets.findMesh(meshName);
                    if (!renderer.mesh.valid()) reader.fail("unknown mesh '" + meshName + "'");
                    if (json.contains("material")) {
                        const std::string materialName = json["material"].get<std::string>();
                        renderer.material = assets.findMaterial(materialName);
                        if (!renderer.material.valid()) reader.fail("unknown material '" + materialName + "'");
                    }
                    scene.add<MeshRenderer>(entity, renderer);
                }

                if (json.contains("camera")) {
                    CameraComponent camera;
                    const Json& settings = json["camera"];
                    camera.fovY = Angle::degrees(settings.value("fov", camera.fovY.degrees())); // written in degrees in the file
                    camera.nearPlane = settings.value("near", camera.nearPlane);
                    camera.farPlane = settings.value("far", camera.farPlane);
                    scene.add<CameraComponent>(entity, camera);
                    if (settings.value("active", true)) scene.setActiveCamera(entity);
                }

                if (json.contains("light")) {
                    DirectionalLight light;
                    if (json["light"].contains("direction")) light.direction = reader.vec3(json["light"]["direction"], "light direction");
                    scene.add<DirectionalLight>(entity, light);
                }

                for (const Json& script : json.value("scripts", Json::array())) {
                    const std::string type = script.at("type").get<std::string>();
                    try {
                        attachScript(scene, entity, type, scripts.create(type, toParams(script, reader)));
                    } catch (const std::out_of_range& error) {
                        reader.fail(error.what());
                    }
                }
            }
        } catch (const Json::exception& error) {
            reader.fail(std::string("has a problem: ") + error.what());
        }
        return created;
    }

} // Lens::Engine

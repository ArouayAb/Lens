// Prints what a scene file or a glTF model contains. Needs no GPU and no window: assets are created on the
// null graphics backend, which makes this a good example of a tool built on the engine.
//
//   lens_inspect <scene.json | model.gltf | model.glb>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <lens/engine/Assets.hpp>
#include <lens/engine/Scene.hpp>
#include <lens/engine/SceneLoader.hpp>
#include <lens/engine/ScriptRegistry.hpp>
#include <lens/rhi/null/NullDevice.hpp>

namespace {

    using namespace Lens::Engine;

    std::string vec(const Lens::Vec3& v)
    {
        char text[64];
        std::snprintf(text, sizeof(text), "(%.2f, %.2f, %.2f)", static_cast<double>(v.x), static_cast<double>(v.y), static_cast<double>(v.z));
        return text;
    }

    Lens::Vec3 eulerDegrees(const Lens::Quat& rotation)
    {
        const Lens::EulerAngles angles = rotation.toEuler();
        return {angles.x.degrees(), angles.y.degrees(), angles.z.degrees()};
    }

    void print(const Scene& scene, const Assets& assets)
    {
        std::cout << scene.entityCount() << " entities, " << assets.meshCount() << " meshes, "
                  << assets.materialCount() << " materials\n\n";

        for (const auto [entity, name, transform] : scene.registry().view<const Name, const Transform>().each()) {
            std::cout << "- " << (name.value.empty() ? "(unnamed)" : name.value) << '\n';
            std::cout << "    position " << vec(transform.position)
                      << "  rotation " << vec(eulerDegrees(transform.rotation))
                      << "  scale " << vec(transform.scale) << '\n';

            if (const auto* renderer = scene.registry().try_get<MeshRenderer>(entity)) {
                std::cout << "    mesh #" << renderer->mesh.index << ", material "
                          << (renderer->material.valid() ? "#" + std::to_string(renderer->material.index) : "default") << '\n';
            }
            if (const auto* camera = scene.registry().try_get<CameraComponent>(entity)) {
                std::cout << "    camera fov " << camera->fovY.degrees() << (scene.activeCamera() == entity ? " (active)" : "") << '\n';
            }
            if (scene.registry().all_of<DirectionalLight>(entity)) {
                std::cout << "    directional light " << vec(scene.get<DirectionalLight>(entity).direction) << '\n';
            }
            if (const auto* scripts = scene.registry().try_get<Scripts>(entity)) {
                std::cout << "    scripts:";
                for (const auto& entry : scripts->entries) std::cout << ' ' << entry.type;
                std::cout << '\n';
            }
        }
    }

} // namespace

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::cerr << "usage: lens_inspect <scene.json | model.gltf | model.glb>\n";
        return EXIT_FAILURE;
    }

    try {
        const std::filesystem::path file = argv[1];
        Lens::Rhi::Null::NullDevice device;
        Assets assets(device);
        Scene scene;
        ScriptRegistry scripts;
        registerBuiltinScripts(scripts);

        if (file.extension() == ".json") {
            loadScene(file, scene, assets, scripts);
        } else {
            const Model model = assets.loadModel(file);
            scene.instantiate(model);
        }
        print(scene, assets);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

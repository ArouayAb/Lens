// Prints what a scene file or a glTF model contains. Needs no GPU and no window: it runs the engine headless on
// the null backend, which makes this a good example of a tool built on the public API.
//
//   lens_inspect <scene.json | model.gltf | model.glb>
#include <lens/lens.hpp>

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

namespace {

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

    void print(const Lens::Scene& scene)
    {
        std::cout << scene.entityCount() << " entities\n\n";

        scene.forEach([&](Lens::EntityId entity) {
            const std::string name = scene.name(entity);
            const Lens::Transform& transform = scene.transform(entity);
            std::cout << "- " << (name.empty() ? "(unnamed)" : name) << '\n';
            if (const Lens::EntityId parent = scene.parent(entity); !parent.isNull()) {
                std::cout << "    parent " << scene.name(parent) << " (the transform is relative to it)\n";
            }
            std::cout << "    position " << vec(transform.position)
                      << "  rotation " << vec(eulerDegrees(transform.rotation))
                      << "  scale " << vec(transform.scale) << '\n';

            if (scene.hasMesh(entity)) {
                const Lens::MeshRenderer renderer = scene.meshRenderer(entity);
                std::cout << "    mesh #" << renderer.mesh.index << ", material "
                          << (renderer.material.valid() ? "#" + std::to_string(renderer.material.index) : "default") << '\n';
            }
            if (scene.hasCamera(entity)) {
                std::cout << "    camera fov " << scene.camera(entity).fovY.degrees() << (scene.activeCamera() == entity ? " (active)" : "") << '\n';
            }
            if (scene.hasLight(entity)) {
                std::cout << "    directional light " << vec(scene.light(entity).direction) << '\n';
            }
            if (scene.object(entity) != nullptr) {
                const std::string type = scene.typeName(entity);
                std::cout << "    type: " << (type.empty() ? "(made in code)" : type) << '\n';
            }
        });
    }

} // namespace

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::cerr << "usage: lens_inspect <scene.json | model.gltf | model.glb>\n";
        return EXIT_FAILURE;
    }

    try {
        const std::string file = argv[1];
        Lens::EngineConfig config;
        config.headless = true;
        config.device.backend = Lens::Backend::Null;
        auto engine = Lens::Engine::create(config);

        if (file.size() >= 5 && file.compare(file.size() - 5, 5, ".json") == 0) {
            if (engine->scene().loadFile(file.c_str()) < 0) throw Lens::Error(Lens::lastError());
        } else {
            const Lens::ModelHandle model = engine->assets().loadModel(file.c_str());
            if (!model.valid()) throw Lens::Error(Lens::lastError());
            engine->scene().instantiate(engine->assets(), model);
        }
        print(engine->scene());
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

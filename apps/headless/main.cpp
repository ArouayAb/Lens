// Renders the scene without a window and writes it to a PNG.
//
//   lens_headless [--output scene.png|scene.ppm] [--width 1280] [--height 720] [--time 1.0]
//                 [--scene file.json] [--model file.gltf] [--plugin library] [--backend vulkan|null]
#include <cstdlib>
#include <iostream>
#include <lens/backends/DeviceFactory.hpp>
#include <lens/common/ImageIO.hpp>
#include <lens/engine/Assets.hpp>
#include <lens/engine/Renderer.hpp>
#include <lens/engine/PluginManager.hpp>
#include <lens/engine/Scene.hpp>
#include <lens/engine/SceneLoader.hpp>
#include <lens/engine/ScriptRegistry.hpp>
#include <string>
#include <vector>

namespace {

    struct Options {
        std::string output{"scene.png"};
        std::string scene{LENS_RESOURCE_DIR "/scenes/demo.json"};
        std::string model; // optional glTF file to add to the scene
        std::vector<std::string> plugins;
        uint32_t width{1280};
        uint32_t height{720};
        double time{1.0};
        Lens::Rhi::BackendKind backend{Lens::Rhi::BackendKind::Vulkan};
    };

    Options parseArguments(int argc, char** argv)
    {
        Options options;
        options.backend = Lens::Backends::backendFromEnvironment();
        for (int i = 1; i < argc; ++i) {
            const std::string name = argv[i];
            const auto value = [&]() -> std::string {
                if (i + 1 >= argc) throw std::invalid_argument(name + " needs a value");
                return argv[++i];
            };
            if (name == "--output") options.output = value();
            else if (name == "--width") options.width = static_cast<uint32_t>(std::stoul(value()));
            else if (name == "--height") options.height = static_cast<uint32_t>(std::stoul(value()));
            else if (name == "--time") options.time = std::stod(value());
            else if (name == "--scene") options.scene = value();
            else if (name == "--model") options.model = value();
            else if (name == "--plugin") options.plugins.push_back(value());
            else if (name == "--backend") {
                const std::string backend = value();
                options.backend = backend == "null" ? Lens::Rhi::BackendKind::Null : Lens::Rhi::BackendKind::Vulkan;
            } else throw std::invalid_argument("Unknown option " + name);
        }
        return options;
    }

} // namespace

int main(int argc, char** argv)
{
    try {
        const Options options = parseArguments(argc, argv);

        // No window: the device needs no surface and the target is an image.
        auto device = Lens::Backends::createDevice(options.backend, {nullptr, true});
        std::clog << "GPU: " << device->name() << '\n';

        auto target = device->createOffscreenTarget({options.width, options.height});
        Lens::ImageData image;
        {
            Lens::Engine::Assets assets(*device);

            // Destruction runs in reverse declaration order, and plugin code must outlive everything that holds
            // it: the scene (scripts) goes first, then the registry (script factories), then the plugin manager
            // unloads the libraries. So the manager is declared first.
            Lens::Engine::PluginManager plugins;
            Lens::Engine::ScriptRegistry scripts;
            Lens::Engine::Scene scene;
            Lens::Engine::registerBuiltinScripts(scripts);
            Lens::Engine::PluginContext pluginContext{scripts, assets, scene};
            for (const std::string& plugin : options.plugins) plugins.load(plugin, pluginContext);

            Lens::Engine::loadScene(options.scene, scene, assets, scripts);
            if (!options.model.empty()) {
                const Lens::Engine::Model model = assets.loadModel(options.model);
                scene.instantiate(model, Lens::Engine::Transform{{0.0f, -1.25f, -1.0f}, {1.0f, 0.0f, 0.0f, 0.0f}, glm::vec3(1.0f)});
                std::clog << "Loaded " << options.model << " (" << model.parts.size() << " parts)\n";
            }

            // Run the scripts once at the chosen time. Spin and Orbit depend only on the time, so this is reproducible.
            const Lens::Platform::Input input;
            Lens::Engine::updateScripts(scene, assets, input, 0.0, options.time);

            Lens::Engine::Renderer renderer(*device, *target, assets);
            renderer.drawFrame(scene);
            // readback() waits for the GPU, so the renderer's resources are not destroyed while still in use.
            image = target->readback();
        }

        Lens::saveImage(options.output, image);
        std::clog << "Wrote " << options.output << " (" << options.width << "x" << options.height << ")\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

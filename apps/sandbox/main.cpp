// The windowed application.
//
//   lens [scene.json | model.gltf] [--plugin library]
//
// With no argument it shows resources/scenes/demo.json. A .gltf/.glb file is placed on the demo floor instead.
// Controls (with the FlyCamera script): W A S D, Q/E, Shift; hold the right mouse button to look. Esc quits.
#include <cstdlib>
#include <iostream>
#include <lens/backends/DeviceFactory.hpp>
#include <lens/engine/Application.hpp>
#include <lens/engine/NativeWindow.hpp>
#include <lens/engine/SceneLoader.hpp>
#include <lens/platform/Window.hpp>
#include <string>
#include <vector>

int main(int argc, char** argv)
{
    try {
        std::filesystem::path sceneFile = LENS_RESOURCE_DIR "/scenes/demo.json";
        std::filesystem::path modelFile;
        std::vector<std::filesystem::path> plugins;
        for (int i = 1; i < argc; ++i) {
            const std::string argument = argv[i];
            if (argument == "--plugin" && i + 1 < argc) {
                plugins.emplace_back(argv[++i]);
            } else if (std::filesystem::path(argument).extension() == ".json") {
                sceneFile = argument;
            } else {
                modelFile = argument;
            }
        }

        Lens::Platform::Window window;
        const Lens::Rhi::NativeWindow nativeWindow = Lens::Engine::makeNativeWindow(window);

        // Declared before the application: the device must outlive everything created from it.
        auto device = Lens::Backends::createDevice(Lens::Backends::backendFromEnvironment(), {&nativeWindow, true});
        std::clog << "GPU: " << device->name() << '\n';

        Lens::Engine::Application application(window, *device);
        for (const auto& plugin : plugins) {
            application.loadPlugin(plugin); // before the scene, so the scene can use the plugin's scripts
        }

        const size_t entities = Lens::Engine::loadScene(sceneFile, application.scene(), application.assets(), application.scripts());
        std::clog << "Loaded " << sceneFile.string() << " (" << entities << " entities)\n";

        if (!modelFile.empty()) {
            const Lens::Engine::Model model = application.assets().loadModel(modelFile);
            // The demo floor's top surface is at y = -1.25; put the model behind the cubes.
            application.scene().instantiate(model, Lens::Engine::Transform{{0.0f, -1.25f, -1.0f}, {1.0f, 0.0f, 0.0f, 0.0f}, glm::vec3(1.0f)});
            std::clog << "Loaded " << modelFile.string() << " (" << model.parts.size() << " parts)\n";
        }

        application.run();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

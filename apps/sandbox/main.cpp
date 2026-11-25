// The windowed application: a demo scene, plus an optional glTF model.
//
//   lens [model.gltf]
#include <cstdlib>
#include <iostream>
#include <lens/backends/DeviceFactory.hpp>
#include <lens/engine/Application.hpp>
#include <lens/engine/DemoScene.hpp>
#include <lens/engine/NativeWindow.hpp>
#include <lens/platform/Window.hpp>

int main(int argc, char** argv)
{
    try {
        Lens::Platform::Window window;
        const Lens::Rhi::NativeWindow nativeWindow = Lens::Engine::makeNativeWindow(window);

        // Declared before the application: the device must outlive everything created from it.
        auto device = Lens::Backends::createDevice(Lens::Backends::backendFromEnvironment(), {&nativeWindow, true});
        std::clog << "GPU: " << device->name() << '\n';

        Lens::Engine::Application application(window, *device);
        const Lens::Engine::DemoScene demo = Lens::Engine::buildDemoScene(application.assets(), application.scene());

        if (argc > 1) {
            const Lens::Engine::Model model = application.assets().loadModel(argv[1]);
            Lens::Engine::placeModelOnDemoFloor(application.scene(), model);
            std::clog << "Loaded " << argv[1] << " (" << model.parts.size() << " parts)\n";
        }

        application.onUpdate([demo](const Lens::Engine::UpdateContext& context) {
            Lens::Engine::animateDemoScene(context.scene, demo, context.time);
        });
        application.run();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

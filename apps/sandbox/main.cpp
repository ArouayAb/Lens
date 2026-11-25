#include <cstdlib>
#include <iostream>
#include <lens/backends/DeviceFactory.hpp>
#include <lens/engine/Application.hpp>
#include <lens/engine/NativeWindow.hpp>
#include <lens/platform/Window.hpp>

int main()
{
    try {
        Lens::Platform::Window window;
        const Lens::Rhi::NativeWindow nativeWindow = Lens::Engine::makeNativeWindow(window);

        // Declared before the application: the device must outlive everything created from it.
        auto device = Lens::Backends::createDevice(Lens::Backends::backendFromEnvironment(), {&nativeWindow, true});
        std::clog << "GPU: " << device->name() << '\n';

        Lens::Engine::Application application(window, *device);
        application.run();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

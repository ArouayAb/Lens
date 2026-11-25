// Renders the scene without a window and writes it to a PNG.
//
//   lens_headless [--output scene.png|scene.ppm] [--width 1280] [--height 720] [--time 1.0]
//                 [--model file.gltf] [--backend vulkan|null]
#include <cstdlib>
#include <iostream>
#include <lens/backends/DeviceFactory.hpp>
#include <lens/common/ImageIO.hpp>
#include <lens/engine/Assets.hpp>
#include <lens/engine/DemoScene.hpp>
#include <lens/engine/Renderer.hpp>
#include <lens/engine/Scene.hpp>
#include <string>

namespace {

    struct Options {
        std::string output{"scene.png"};
        std::string model; // optional glTF file to add to the scene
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
            else if (name == "--model") options.model = value();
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
            Lens::Engine::Scene scene;
            const Lens::Engine::DemoScene demo = Lens::Engine::buildDemoScene(assets, scene);
            if (!options.model.empty()) {
                const Lens::Engine::Model model = assets.loadModel(options.model);
                Lens::Engine::placeModelOnDemoFloor(scene, model);
                std::clog << "Loaded " << options.model << " (" << model.parts.size() << " parts)\n";
            }
            Lens::Engine::animateDemoScene(scene, demo, options.time);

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

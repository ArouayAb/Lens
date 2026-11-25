// Renders the scene to a PNG without a window, using only the public Lens API.
//
//   lens_offscreen [--output scene.png] [--width 1280] [--height 720] [--time 1.0]
//                  [--scene file.json] [--model file.gltf] [--backend vulkan|null]
//
// Writing .ppm instead of .png is not supported here; use scripts/compare_ppm.py on captured frames for that.
#include <lens/lens.hpp>

#include <cstdlib>
#include <iostream>
#include <string>

int main(int argc, char** argv)
{
    try {
        std::string output = "scene.png";
        std::string sceneFile = LENS_RESOURCE_DIR "/scenes/demo.json";
        std::string modelFile;
        int width = 1280;
        int height = 720;
        double time = 1.0;
        Lens::Backend backend = Lens::Backend::Vulkan;
        if (const char* value = std::getenv("LENS_BACKEND"); value != nullptr && std::string(value) == "null") backend = Lens::Backend::Null;

        for (int i = 1; i < argc; ++i) {
            const std::string name = argv[i];
            const auto value = [&]() -> std::string {
                if (i + 1 >= argc) throw std::invalid_argument(name + " needs a value");
                return argv[++i];
            };
            if (name == "--output") output = value();
            else if (name == "--width") width = std::stoi(value());
            else if (name == "--height") height = std::stoi(value());
            else if (name == "--time") time = std::stod(value());
            else if (name == "--scene") sceneFile = value();
            else if (name == "--model") modelFile = value();
            else if (name == "--backend") backend = value() == "null" ? Lens::Backend::Null : Lens::Backend::Vulkan;
            else throw std::invalid_argument("Unknown option " + name);
        }

        Lens::EngineConfig config;
        config.headless = true;
        config.backend = backend;
        config.useFixedTime = true;
        config.fixedTime = time;
        auto engine = Lens::Engine::create(config);
        std::clog << "GPU: " << engine->gpuName() << '\n';

        if (engine->scene().loadFile(sceneFile.c_str()) < 0) throw Lens::Error(Lens::lastError());
        if (!modelFile.empty()) {
            const Lens::ModelHandle model = engine->assets().loadModel(modelFile.c_str());
            if (!model.valid()) throw Lens::Error(Lens::lastError());
            Lens::Transform root;
            root.position = {0.0f, -1.25f, -1.0f};
            engine->scene().instantiate(engine->assets(), model, root);
        }

        // One frame runs the scripts at the fixed time (they only depend on time, so the picture is reproducible).
        if (!engine->beginFrame()) throw Lens::Error("the engine stopped before the first frame");
        if (!engine->renderToFile({width, height}, output.c_str())) throw Lens::Error(Lens::lastError());
        std::clog << "Wrote " << output << " (" << width << "x" << height << ")\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

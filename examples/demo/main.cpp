// The windowed demo, built only on the public Lens API.
//
//   lens_demo [scene.json] [model.gltf|model.glb]
//
// With no argument it shows resources/scenes/demo.json. A model is placed on the demo floor.
// Controls (FlyCamera script): W A S D, Q/E, Shift; hold the right mouse button to look. Esc quits.
//
// For tests and tools, a few environment variables are read here (they are not part of the library):
//   LENS_BACKEND=vulkan|null  LENS_FIXED_TIME=<seconds>  LENS_RESIZE_AT_FRAME=<n>  LENS_EXIT_AFTER_FRAMES=<n>
#include <lens/lens.hpp>

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

    long long environmentNumber(const char* name, long long fallback)
    {
        const char* value = std::getenv(name);
        return value != nullptr ? std::stoll(value) : fallback;
    }

    bool endsWith(const std::string& text, const std::string& suffix)
    {
        return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
    }

} // namespace

int main(int argc, char** argv)
{
    try {
        std::string sceneFile = LENS_RESOURCE_DIR "/scenes/demo.json";
        std::string modelFile;
        for (int i = 1; i < argc; ++i) {
            const std::string argument = argv[i];
            (endsWith(argument, ".json") ? sceneFile : modelFile) = argument;
        }

        Lens::EngineConfig config;
        config.title = "Lens";
        config.showFrameRate = true;
        if (const char* backend = std::getenv("LENS_BACKEND"); backend != nullptr && std::string(backend) == "null") {
            config.backend = Lens::Backend::Null;
        }
        if (const char* fixed = std::getenv("LENS_FIXED_TIME")) {
            config.useFixedTime = true;
            config.fixedTime = std::stod(fixed);
        }

        auto engine = Lens::Engine::create(config);
        std::clog << "GPU: " << engine->gpuName() << '\n';

        const long long entities = engine->scene().loadFile(sceneFile.c_str());
        if (entities < 0) throw Lens::Error(Lens::lastError());
        std::clog << "Loaded " << sceneFile << " (" << entities << " entities)\n";

        if (!modelFile.empty()) {
            const Lens::ModelHandle model = engine->assets().loadModel(modelFile.c_str());
            if (!model.valid()) throw Lens::Error(Lens::lastError());
            // The demo floor's top surface is at y = -1.25; put the model behind the cubes.
            Lens::Transform root;
            root.position = {0.0f, -1.25f, -1.0f};
            const auto parts = engine->scene().instantiate(engine->assets(), model, root);
            std::clog << "Loaded " << modelFile << " (" << parts.size() << " parts)\n";
        }

        const long long resizeAt = environmentNumber("LENS_RESIZE_AT_FRAME", -1);
        const long long exitAfter = environmentNumber("LENS_EXIT_AFTER_FRAMES", -1);

        engine->run([&](Lens::Engine& running, double) {
            const auto frame = static_cast<long long>(running.frameCount());
            if (Lens::Window* window = running.window()) {
                if (running.input().wasPressed(Lens::Key::Escape)) window->requestClose();
                if (frame == resizeAt) window->resize({900, 500});
            }
            if (exitAfter >= 0 && frame >= exitAfter) running.requestQuit();
        });
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

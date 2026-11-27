// The windowed demo, built only on the public Lens API.
//
//   lens_demo [scene.json] [model.gltf|model.glb] [--selftest]      (and the options of every Lens program: --help)
//
// With no argument it shows resources/scenes/demo.json. A model is placed on the demo floor.
// Controls (FlyCamera entity type): W A S D, Q/E, Shift; hold the right mouse button to look. Esc quits.
//
// There is no main(): the engine runs the program (see lens.json for its title, and docs/entities.md). DemoGame only handles what is the demo's own: which
// scene and model to show, and the self-test. --selftest resizes the window by itself after 60 frames and quits after 240 (the end-to-end tests use it).
#include <lens/lens.hpp>

#include <iostream>
#include <string>

namespace {

    bool endsWith(const std::string& text, const std::string& suffix)
    {
        return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
    }

    class DemoGame final : public Lens::Game {
    public:
        size_t onOption(const char* const* arguments, size_t) override
        {
            const std::string argument = arguments[0];
            if (argument == "--selftest") selftest_ = true;
            else if (endsWith(argument, ".json")) sceneFile_ = argument;
            else if (endsWith(argument, ".gltf") || endsWith(argument, ".glb")) modelFile_ = argument;
            else return 0;
            return 1;
        }

        [[nodiscard]] const char* usage() const override
        {
            return "  scene.json        the scene to show (default: resources/scenes/demo.json)\n"
                   "  model.gltf|.glb   a model to place on the floor\n"
                   "  --selftest        resizes the window by itself, then quits (the end-to-end tests use it)\n";
        }

        void onStart(Lens::Engine& engine, const Lens::GameInfo&) override
        {
            engine_ = &engine;
            std::clog << "GPU: " << engine.gpuName() << '\n';

            const long long entities = engine.scene().loadFile(sceneFile_.c_str());
            if (entities < 0) throw Lens::Error(Lens::lastError());
            std::clog << "Loaded " << sceneFile_ << " (" << entities << " entities)\n";

            if (!modelFile_.empty()) {
                const Lens::ModelHandle model = engine.assets().loadModel(modelFile_.c_str());
                if (!model.valid()) throw Lens::Error(Lens::lastError());
                // The demo floor's top surface is at y = -1.25; put the model behind the cubes.
                Lens::Transform root;
                root.position = {0.0f, -1.25f, -1.0f};
                const auto parts = engine.scene().instantiate(engine.assets(), model, root);
                std::clog << "Loaded " << modelFile_ << " (" << parts.size() << " parts)\n";
            }
        }

        void onUpdate(double) override
        {
            const auto frame = static_cast<long long>(engine_->frameCount());
            if (Lens::Window* window = engine_->window()) {
                if (engine_->input().wasPressed(Lens::Key::Escape)) window->requestClose();
                if (selftest_ && frame == 60) window->resize({900, 500});
            }
            if (selftest_ && frame >= 240) engine_->requestQuit();
        }

        void onShutdown() override
        {
            if (selftest_) std::cout << "Selftest finished\n";
        }

    private:
        std::string sceneFile_ = LENS_RESOURCE_DIR "/scenes/demo.json";
        std::string modelFile_;
        bool selftest_{false};
        Lens::Engine* engine_{nullptr};
    };

} // namespace

LENS_GAME(DemoGame);

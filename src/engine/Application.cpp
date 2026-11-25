#include <lens/engine/Application.hpp>

#include <cstdlib>
#include <format>
#include <iostream>
#include <lens/platform/Clock.hpp>

namespace Lens::Engine {

    Application::Application(Platform::Window& window, Rhi::Device& device) :
        window_(window),
        device_(device),
        assets_(std::make_unique<Assets>(device)),
        target_(device.createWindowTarget(makeNativeWindow(window))),
        renderer_(std::make_unique<Renderer>(device, *target_, *assets_))
    {
        registerBuiltinScripts(scripts_);
    }

    void Application::loadPlugin(const std::filesystem::path& library)
    {
        PluginContext context{scripts_, *assets_, scene_};
        const Plugin& plugin = plugins_.load(library, context);
        std::clog << "Loaded plugin " << plugin.name() << '\n';
    }

    Application::~Application()
    {
        // The GPU may still be working on the last frames; wait before the renderer's resources are destroyed.
        device_.waitIdle();
    }

    void Application::run()
    {
        // Test hooks, used by scripts/ to exercise resizing and shutdown without a human:
        //   LENS_FIXED_TIME=S          the update callback sees time S instead of the real time (reproducible captures)
        //   LENS_EXIT_AFTER_FRAMES=N   closes the window after N frames
        //   LENS_RESIZE_AT_FRAME=N     resizes the window at frame N and again at frame 2N
        const auto readEnv = [](const char* name) -> uint64_t {
            const char* value = std::getenv(name);
            return value != nullptr ? std::strtoull(value, nullptr, 10) : 0;
        };
        const uint64_t exitAfter = readEnv("LENS_EXIT_AFTER_FRAMES");
        const uint64_t resizeAt = readEnv("LENS_RESIZE_AT_FRAME");
        const char* fixedTime = std::getenv("LENS_FIXED_TIME");

        Platform::Clock clock;
        uint64_t frame = 0;
        uint64_t framesThisSecond = 0;
        double secondTimer = 0.0;

        while (!window_.shouldClose()) {
            window_.input().newFrame();
            window_.pollEvents();
            const double deltaTime = clock.tick();

            if (window_.input().wasPressed(Platform::Key::Escape)) {
                window_.requestClose();
            }

            // Show the frame rate in the title once per second.
            ++framesThisSecond;
            secondTimer += deltaTime;
            if (secondTimer >= 1.0) {
                const double fps = static_cast<double>(framesThisSecond) / secondTimer;
                window_.setTitle(std::format("Lens [{:.2f} ms - {:.0f} FPS]", 1000.0 / fps, fps));
                framesThisSecond = 0;
                secondTimer = 0.0;
            }

            const double time = fixedTime != nullptr ? std::strtod(fixedTime, nullptr) : clock.elapsed();
            updateScripts(scene_, *assets_, window_.input(), deltaTime, time);
            const UpdateContext context{deltaTime, time, scene_, *assets_, window_.input()};
            plugins_.update(context);
            if (update_) {
                update_(context);
            }
            renderer_->drawFrame(scene_);

            ++frame;
            if (resizeAt != 0 && frame == resizeAt) window_.resize(900, 500);
            if (resizeAt != 0 && frame == 2 * resizeAt) window_.resize(1300, 700);
            if (exitAfter != 0 && frame >= exitAfter) window_.requestClose();
        }
    }

} // Lens::Engine

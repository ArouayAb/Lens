#pragma once

#include <functional>
#include <lens/engine/Assets.hpp>
#include <lens/engine/NativeWindow.hpp>
#include <lens/engine/Renderer.hpp>
#include <lens/engine/Scene.hpp>
#include <lens/platform/Input.hpp>
#include <lens/platform/Window.hpp>
#include <lens/rhi/Device.hpp>
#include <memory>

namespace Lens::Engine {

    // What an update callback gets each frame.
    struct UpdateContext {
        double deltaTime;               // seconds since the previous frame
        double time;                    // seconds since the application started running
        Scene& scene;
        Assets& assets;
        const Platform::Input& input;
    };

    // The heart of a Lens program: owns the scene and the assets, connects a window, a graphics device and a
    // renderer, and runs the frame loop until the window closes. The window and the device are created by the
    // caller and must outlive it.
    class Application {
    public:
        Application(Platform::Window& window, Rhi::Device& device);
        ~Application();

        [[nodiscard]] Scene& scene() noexcept { return scene_; }
        [[nodiscard]] Assets& assets() noexcept { return *assets_; }

        // Called once per frame, before drawing. This is where game logic runs.
        using UpdateCallback = std::function<void(const UpdateContext&)>;
        void onUpdate(UpdateCallback callback) { update_ = std::move(callback); }

        void run();

    private:
        Platform::Window& window_;
        Rhi::Device& device_;
        // Declaration order is destruction order backwards: the renderer goes first, the assets last.
        std::unique_ptr<Assets> assets_;
        Scene scene_;
        std::unique_ptr<Rhi::RenderTarget> target_;
        std::unique_ptr<Renderer> renderer_;
        UpdateCallback update_;
    };

} // Lens::Engine

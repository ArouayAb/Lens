#pragma once

#include <functional>
#include <lens/engine/Assets.hpp>
#include <lens/engine/NativeWindow.hpp>
#include <lens/engine/PluginManager.hpp>
#include <lens/engine/Renderer.hpp>
#include <lens/engine/Scene.hpp>
#include <lens/engine/ScriptRegistry.hpp>
#include <lens/engine/UpdateContext.hpp>
#include <lens/platform/Input.hpp>
#include <lens/platform/Window.hpp>
#include <lens/rhi/Device.hpp>
#include <memory>

namespace Lens::Engine {

    // The heart of a Lens program: owns the scene and the assets, connects a window, a graphics device and a
    // renderer, and runs the frame loop until the window closes. The window and the device are created by the
    // caller and must outlive it.
    class Application {
    public:
        Application(Platform::Window& window, Rhi::Device& device);
        ~Application();

        [[nodiscard]] Scene& scene() noexcept { return scene_; }
        [[nodiscard]] Assets& assets() noexcept { return *assets_; }
        [[nodiscard]] ScriptRegistry& scripts() noexcept { return scripts_; }

        // Loads a plugin library (see Plugin.hpp). Its scripts become available to scenes loaded afterwards.
        void loadPlugin(const std::filesystem::path& library);

        // Called once per frame after the scripts and plugins, before drawing. For logic that does not belong
        // to any one entity.
        using UpdateCallback = std::function<void(const UpdateContext&)>;
        void onUpdate(UpdateCallback callback) { update_ = std::move(callback); }

        void run();

    private:
        Platform::Window& window_;
        Rhi::Device& device_;
        // Declaration order is destruction order backwards: the renderer goes first, then the scene (and the
        // scripts in it), then the plugins whose code those scripts run, and the assets last.
        std::unique_ptr<Assets> assets_;
        PluginManager plugins_;
        ScriptRegistry scripts_;
        Scene scene_;
        std::unique_ptr<Rhi::RenderTarget> target_;
        std::unique_ptr<Renderer> renderer_;
        UpdateCallback update_;
    };

} // Lens::Engine

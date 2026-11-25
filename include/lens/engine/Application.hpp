#pragma once

#include <lens/engine/NativeWindow.hpp>
#include <lens/engine/Renderer.hpp>
#include <lens/platform/Window.hpp>
#include <lens/rhi/Device.hpp>
#include <memory>

namespace Lens::Engine {

    // The heart of a Lens program: connects a window, a graphics device and a renderer and runs the frame
    // loop until the window closes. The window and the device are created by the caller and must outlive it.
    class Application {
    public:
        Application(Platform::Window& window, Rhi::Device& device);
        ~Application();

        void run();

    private:
        Platform::Window& window_;
        Rhi::Device& device_;
        std::unique_ptr<Rhi::RenderTarget> target_;
        std::unique_ptr<Renderer> renderer_;
    };

} // Lens::Engine

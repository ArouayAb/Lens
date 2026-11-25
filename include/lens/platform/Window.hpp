#pragma once

#include <GLFW/glfw3.h>
#include <cstdint>
#include <lens/platform/Input.hpp>
#include <memory>
#include <string>
#include <utility>

namespace Lens::Platform {

    // A GLFW window without any graphics API attached (the rendering layer creates its own surface for it).
    // It does not run a loop: the application polls events and decides when to stop.
    class Window {
    public:
        Window();
        ~Window();
        Window(const Window&) = delete;
        Window& operator=(const Window&) = delete;

        [[nodiscard]] GLFWwindow* handle() const noexcept { return window_.get(); }

        // Processes pending window and input events. Call once per frame, after Input::newFrame().
        void pollEvents();
        [[nodiscard]] bool shouldClose() const;
        void requestClose() noexcept { glfwSetWindowShouldClose(window_.get(), GLFW_TRUE); }

        void setTitle(const std::string& title);
        void resize(int width, int height) noexcept { glfwSetWindowSize(window_.get(), width, height); }

        // Hides the cursor and reports unlimited relative movement, as used by mouse-look cameras.
        void setCursorCaptured(bool captured);

        [[nodiscard]] Input& input() noexcept { return input_; }
        [[nodiscard]] const Input& input() const noexcept { return input_; }

        // Size of the drawable area in pixels (twice the window size on Retina displays).
        [[nodiscard]] std::pair<int, int> framebufferSize() const;

    private:
        struct DestroyGLFWwindow {
            void operator()(GLFWwindow* ptr) const { glfwDestroyWindow(ptr); }
        };

        static constexpr uint32_t width_ = 1920;
        static constexpr uint32_t height_ = 1080;

        Input input_;
        std::unique_ptr<GLFWwindow, DestroyGLFWwindow> window_;
    };

} // Lens::Platform

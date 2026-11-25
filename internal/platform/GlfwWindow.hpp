#pragma once

#include <GLFW/glfw3.h>
#include <lens/Input.hpp>
#include <lens/Window.hpp>
#include <memory>
#include <string>

namespace Lens::Internal {

    struct WindowSettings {
        std::string title;
        SizeI size;
        bool resizable{true};
    };

    // The Window interface on top of GLFW. GLFW is only known in here: the rest of Lens (and your program) sees
    // the Window interface only.
    class GlfwWindow final : public Window {
    public:
        // Keyboard and mouse events are sent to `input`, which must outlive the window.
        GlfwWindow(const WindowSettings& settings, InputSink& input);
        ~GlfwWindow();
        GlfwWindow(const GlfwWindow&) = delete;
        GlfwWindow& operator=(const GlfwWindow&) = delete;

        // Processes pending window and input events. Call once per frame.
        void pollEvents();
        [[nodiscard]] GLFWwindow* handle() const noexcept { return window_.get(); }

        // Window
        SizeI size() const override;
        SizeI framebufferSize() const override;
        void setTitle(const char* title) override;
        void resize(SizeI size) override;
        void requestClose() override { glfwSetWindowShouldClose(window_.get(), GLFW_TRUE); }
        bool closeRequested() const override { return glfwWindowShouldClose(window_.get()) == GLFW_TRUE; }
        void setCursorCaptured(bool captured) override;

    private:
        struct DestroyGLFWwindow {
            void operator()(GLFWwindow* ptr) const { glfwDestroyWindow(ptr); }
        };

        std::unique_ptr<GLFWwindow, DestroyGLFWwindow> window_;
    };

} // Lens::Internal

#pragma once

#include <GLFW/glfw3.h>
#include "util/Log.hpp"
#include <lens/Input.hpp>
#include <lens/Window.hpp>
#include <memory>
#if defined(__APPLE__)
#include "platform/MacFullscreen.hpp"
#endif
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
        float contentScale() const override;
        void setTitle(const char* title) override;
        const char* title() const override { return shownTitle_.c_str(); }
        // What the engine adds after the title the game sets (the list of controls). Empty for nothing.
        void setTitleSuffix(std::string suffix);
        void resize(SizeI size) override;
        void setMode(WindowMode mode) override;
        WindowMode mode() const override { return mode_; }
        void requestClose() override { glfwSetWindowShouldClose(window_.get(), GLFW_TRUE); }
        bool closeRequested() const override { return glfwWindowShouldClose(window_.get()) == GLFW_TRUE; }
        void setCursorCaptured(bool captured) override;

    private:
        struct DestroyGLFWwindow {
            void operator()(GLFWwindow* ptr) const { glfwDestroyWindow(ptr); }
        };

        std::unique_ptr<GLFWwindow, DestroyGLFWwindow> window_;
        void showTitle();
        // Makes the window undecorated and as big as the screen.
        void applyBorderless();

        std::string baseTitle_;
        std::string titleSuffix_;
        std::string shownTitle_;
        WindowMode mode_{WindowMode::Windowed};
        // Where and how big the window was while it was windowed, to go back to it.
        int windowedX_{100};
        int windowedY_{100};
        int windowedWidth_{1280};
        int windowedHeight_{720};
#if defined(__APPLE__)
        // Full screen is the native one on macOS. It is asynchronous (the system animates it): mode_ is what is wanted, `transitioning_` says a
        // change that we started is under way, and the notifications of the system settle it (also when the player uses the green button).
        std::unique_ptr<MacFullscreen> nativeFullscreen_;
        bool transitioning_{false};
        void nativeFullscreenChanged(bool entered);
#endif
    };

} // Lens::Internal

#pragma once

#include <GLFW/glfw3.h>
#include <lens/Input.hpp>
#include <lens/Window.hpp>
#include <array>
#include <memory>
#if defined(__APPLE__)
#include "platform/MacFullscreen.hpp"
#endif
#include <string>
#include "platform/WindowModes.hpp"

namespace Lens::Internal {

    struct WindowSettings {
        std::string title;
        SizeI size;
        bool resizable{true};
    };

    // The Window interface on top of GLFW. GLFW is only known in here: the rest of Lens (and your program) sees
    // the Window interface only.
    class GlfwWindow final : public Window, private WindowSystem {
    public:
        // Keyboard, mouse and gamepad events are sent to `input`, which must outlive the window.
        GlfwWindow(const WindowSettings& settings, InputSink& input);
        ~GlfwWindow();
        GlfwWindow(const GlfwWindow&) = delete;
        GlfwWindow& operator=(const GlfwWindow&) = delete;

        // Processes pending window and input events, and looks at the gamepads (GLFW has no events for them: they are read). Call once per frame.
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
        WindowMode mode() const override { return modes_.mode(); }
        void requestClose() override { glfwSetWindowShouldClose(window_.get(), GLFW_TRUE); }
        bool closeRequested() const override { return glfwWindowShouldClose(window_.get()) == GLFW_TRUE; }
        void setCursorCaptured(bool captured) override;

    private:
        struct DestroyGLFWwindow {
            void operator()(GLFWwindow* ptr) const { glfwDestroyWindow(ptr); }
        };

        std::unique_ptr<GLFWwindow, DestroyGLFWwindow> window_;
        void showTitle();
        void pollGamepads();

        InputSink* input_;
        std::array<bool, maxGamepads> padPresent_{}; // which pads were plugged in at the last look, to see them come and go

        // WindowSystem: the GLFW calls the mode changes are made of. Which change to make is WindowModes' business.
        bool hasScreen() const override;
        WindowGeometry geometry() const override;
        void makeWindowed(const WindowGeometry& where) override;
        void makeBorderless() override;
        void makeExclusiveFullscreen() override;
        void restoreDecorated(const WindowGeometry& where) override;
        bool requestNativeFullscreen(bool on) override;

        std::string baseTitle_;
        std::string titleSuffix_;
        std::string shownTitle_;
        WindowModes modes_;
#if defined(__APPLE__)
        // Full screen is the native one on macOS (see WindowModes). Made when the first mode change comes.
        std::unique_ptr<MacFullscreen> nativeFullscreen_;
#endif
    };

} // Lens::Internal

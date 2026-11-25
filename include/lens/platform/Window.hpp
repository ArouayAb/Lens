#pragma once

#include <GLFW/glfw3.h>
#include <cstdint>
#include <memory>
#include <utility>

namespace Lens::Platform {

    // A GLFW window without any graphics API attached (Vulkan creates its own surface for it).
    class Window {
    public:
        Window();
        ~Window();
        Window(const Window&) = delete;
        Window& operator=(const Window&) = delete;

        [[nodiscard]] GLFWwindow* handle() const noexcept { return window_.get(); }
        [[nodiscard]] bool isFramebufferResized() const noexcept { return framebufferResized_; }
        void setFramebufferResized(bool resized) noexcept { framebufferResized_ = resized; }

        void requestClose() noexcept { glfwSetWindowShouldClose(window_.get(), GLFW_TRUE); }
        void resize(int width, int height) noexcept { glfwSetWindowSize(window_.get(), width, height); }

        // Seconds since the window system was initialized.
        [[nodiscard]] static double time() noexcept { return glfwGetTime(); }

        // Size of the drawable area in pixels (twice the window size on Retina displays).
        [[nodiscard]] std::pair<int, int> framebufferSize() const;

        // Runs cb once per iteration until the user closes the window.
        template<typename Callback>
        void startLoop(Callback&& cb, bool showStats)
        {
            while (!glfwWindowShouldClose(window_.get())) {
                if (showStats) {
                    updateStatsInTitle();
                }
                glfwPollEvents();
                cb();
            }
        }

    private:
        struct DestroyGLFWwindow {
            void operator()(GLFWwindow* ptr) const { glfwDestroyWindow(ptr); }
        };

        static void framebufferResizeCallback(GLFWwindow* window, int width, int height);
        void updateStatsInTitle();

        static constexpr uint32_t width_ = 1920;
        static constexpr uint32_t height_ = 1080;

        uint32_t frameCount_{0};
        double lastTime_{0.0};
        bool framebufferResized_{false};
        std::unique_ptr<GLFWwindow, DestroyGLFWwindow> window_;
    };

} // Lens::Platform

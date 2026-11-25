//
// Created by Arouay on 30/03/2023.
//

#pragma once

#include <memory>
#include <GLFW/glfw3.h>
#include <vector>

namespace Lens {

    struct WindowHint {
        int hint;
        int value;
    };

    class Window {
    private:
        struct DestroyGLFWwindow {
            void operator()(GLFWwindow* ptr){
                glfwDestroyWindow(ptr);
            }
        };
        const uint32_t HEIGHT;
        const uint32_t WIDTH;
        uint32_t nbFrames{};
        double lastTime{0.0};
        bool framebufferResized;
        std::unique_ptr<GLFWwindow, DestroyGLFWwindow> window;

        void createWindow(const std::vector<WindowHint>& windowHints);
        void showStats();
    public:
        Window();
        ~Window();

        [[nodiscard]]
        GLFWwindow* getRawWindow();
        [[nodiscard]]
        bool isFramebufferResized() const;
        void setFramebufferResized(bool resized);
        static void framebufferResizeCallback(GLFWwindow* window, int width, int height);

        template<typename Lambda>
        void startLoop(Lambda&& cb, bool showStats) {
            while (!glfwWindowShouldClose(this->window.get()))
            {
                if (showStats)
                    this->showStats();
                glfwPollEvents();
                cb();
            }
        }
    };

} // Lens

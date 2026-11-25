#include <lens/platform/Window.hpp>

#include <format>
#include <stdexcept>

namespace Lens::Platform {

    Window::Window()
    {
        if (glfwInit() != GLFW_TRUE) {
            throw std::runtime_error("Failed to initialize GLFW");
        }

        glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API); // Vulkan: do not create an OpenGL context
        glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

        window_.reset(glfwCreateWindow(static_cast<int>(width_), static_cast<int>(height_), "Lens", nullptr, nullptr));
        if (!window_) {
            glfwTerminate();
            throw std::runtime_error("Failed to create the window");
        }

        glfwSetWindowUserPointer(window_.get(), this);
        glfwSetFramebufferSizeCallback(window_.get(), framebufferResizeCallback);
    }

    Window::~Window()
    {
        window_.reset(); // destroy the window while GLFW is still initialized
        glfwTerminate();
    }

    std::pair<int, int> Window::framebufferSize() const
    {
        int width = 0;
        int height = 0;
        glfwGetFramebufferSize(window_.get(), &width, &height);
        return {width, height};
    }

    void Window::framebufferResizeCallback(GLFWwindow* window, int /*width*/, int /*height*/)
    {
        auto* self = static_cast<Window*>(glfwGetWindowUserPointer(window));
        self->framebufferResized_ = true;
    }

    void Window::updateStatsInTitle()
    {
        const double now = glfwGetTime();
        const double elapsed = now - lastTime_;
        ++frameCount_;

        if (elapsed >= 1.0) {
            const double fps = static_cast<double>(frameCount_) / elapsed;
            glfwSetWindowTitle(window_.get(), std::format("Lens [{:.2f} ms - {:.0f} FPS]", 1000.0 / fps, fps).c_str());
            frameCount_ = 0;
            lastTime_ = now;
        }
    }

} // Lens::Platform

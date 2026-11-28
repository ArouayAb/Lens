#include "rhi/vulkan/swapchain/Surface.hpp"

#include <GLFW/glfw3.h>

namespace Lens::Rhi::Vulkan {

    Surface::Surface(void* nativeWindow, const Instance& instance) : instance_(instance.handle())
    {
        LENS_VK_CHECK(glfwCreateWindowSurface(instance_, static_cast<GLFWwindow*>(nativeWindow), nullptr, &surface_));
    }

    Surface::~Surface()
    {
        vkDestroySurfaceKHR(instance_, surface_, nullptr);
    }

} // Lens::Rhi::Vulkan

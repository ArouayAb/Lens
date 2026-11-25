#include "rhi/vulkan/Surface.hpp"
#include "util/Log.hpp"

#include <GLFW/glfw3.h>

namespace Lens::Rhi::Vulkan {

    Surface::Surface(void* nativeWindow, const Instance& instance) : instance_(instance.handle())
    {
        LENS_LOG_BEGIN(debug, "Surface::Surface", nativeWindow, instance);
        LENS_VK_CHECK(glfwCreateWindowSurface(instance_, static_cast<GLFWwindow*>(nativeWindow), nullptr, &surface_));
        LENS_LOG_END(debug, "Surface::Surface");
    }

    Surface::~Surface()
    {
        LENS_LOG_BEGIN(debug, "Surface::~Surface");
        vkDestroySurfaceKHR(instance_, surface_, nullptr);
        LENS_LOG_END(debug, "Surface::~Surface");
    }

} // Lens::Rhi::Vulkan

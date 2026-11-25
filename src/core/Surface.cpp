#include "Surface.hpp"

namespace Lens {

    Surface::Surface(const Window& window, const Instance& instance) : instance_(instance.handle())
    {
        LENS_VK_CHECK(glfwCreateWindowSurface(instance_, window.handle(), nullptr, &surface_));
    }

    Surface::~Surface()
    {
        vkDestroySurfaceKHR(instance_, surface_, nullptr);
    }

} // Lens

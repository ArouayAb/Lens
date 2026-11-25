#pragma once

#include <vulkan/vulkan_core.h>
#include "Instance.hpp"
#include "VkUtils.hpp"
#include "Window.hpp"

namespace Lens {

    // The part of a window Vulkan can present images to.
    class Surface : Immovable {
    public:
        Surface(const Window& window, const Instance& instance);
        ~Surface();

        [[nodiscard]] VkSurfaceKHR handle() const noexcept { return surface_; }

    private:
        VkInstance instance_;
        VkSurfaceKHR surface_{VK_NULL_HANDLE};
    };

} // Lens

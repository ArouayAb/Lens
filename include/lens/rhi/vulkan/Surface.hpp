#pragma once

#include <vulkan/vulkan_core.h>
#include <lens/rhi/vulkan/Instance.hpp>
#include <lens/rhi/vulkan/VkUtils.hpp>
#include <lens/platform/Window.hpp>

namespace Lens::Rhi::Vulkan {

    // The part of a window Vulkan can present images to.
    class Surface : Immovable {
    public:
        Surface(const Platform::Window& window, const Instance& instance);
        ~Surface();

        [[nodiscard]] VkSurfaceKHR handle() const noexcept { return surface_; }

    private:
        VkInstance instance_;
        VkSurfaceKHR surface_{VK_NULL_HANDLE};
    };

} // Lens::Rhi::Vulkan

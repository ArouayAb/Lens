#pragma once

#include <vulkan/vulkan_core.h>
#include "util/Log.hpp"
#include <vector>

namespace Lens::Rhi::Vulkan {

    // What a surface supports: image count limits, pixel formats and presentation modes.
    struct SwapchainSupportDetails {
        VkSurfaceCapabilitiesKHR capabilities{};
        std::vector<VkSurfaceFormatKHR> formats;
        std::vector<VkPresentModeKHR> presentModes;

        [[nodiscard]] static SwapchainSupportDetails query(VkPhysicalDevice device, VkSurfaceKHR surface);
        [[nodiscard]] bool adequate() const noexcept { return !formats.empty() && !presentModes.empty(); }
    };

} // Lens::Rhi::Vulkan

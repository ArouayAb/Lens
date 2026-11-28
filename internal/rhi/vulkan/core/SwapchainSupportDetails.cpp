#include "rhi/vulkan/core/SwapchainSupportDetails.hpp"

#include "rhi/vulkan/core/VkUtils.hpp"

namespace Lens::Rhi::Vulkan {

    SwapchainSupportDetails SwapchainSupportDetails::query(VkPhysicalDevice device, VkSurfaceKHR surface)
    {
        SwapchainSupportDetails details;
        LENS_VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device, surface, &details.capabilities));

        uint32_t formatCount = 0;
        LENS_VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formatCount, nullptr));
        details.formats.resize(formatCount);
        LENS_VK_CHECK(vkGetPhysicalDeviceSurfaceFormatsKHR(device, surface, &formatCount, details.formats.data()));

        uint32_t modeCount = 0;
        LENS_VK_CHECK(vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &modeCount, nullptr));
        details.presentModes.resize(modeCount);
        LENS_VK_CHECK(vkGetPhysicalDeviceSurfacePresentModesKHR(device, surface, &modeCount, details.presentModes.data()));

        return details;
    }

} // Lens::Rhi::Vulkan

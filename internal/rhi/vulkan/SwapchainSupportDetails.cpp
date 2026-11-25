#include "rhi/vulkan/SwapchainSupportDetails.hpp"
#include "util/Log.hpp"

#include "rhi/vulkan/VkUtils.hpp"

namespace Lens::Rhi::Vulkan {

    SwapchainSupportDetails SwapchainSupportDetails::query(VkPhysicalDevice device, VkSurfaceKHR surface)
    {
        LENS_LOG_BEGIN(debug, "SwapchainSupportDetails::query", device, surface);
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

        { LENS_LOG_END(debug, "SwapchainSupportDetails::query", details); return details; }
    }

} // Lens::Rhi::Vulkan

#pragma once

#include <vulkan/vulkan_core.h>
#include <vector>

namespace dvk {

    struct SwapchainSupportDetails
    {
        VkSurfaceCapabilitiesKHR capabilities;
        std::vector<VkSurfaceFormatKHR> formats;
        std::vector<VkPresentModeKHR> presentModes;

    public:
        void querySwapChainSupportDetails(VkPhysicalDevice device, VkSurfaceKHR surface);
    };
}

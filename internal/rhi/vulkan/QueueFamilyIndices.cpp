#include "rhi/vulkan/QueueFamilyIndices.hpp"
#include "util/Log.hpp"

#include <vector>

namespace Lens::Rhi::Vulkan {

    std::optional<QueueFamilyIndices> findQueueFamilies(VkPhysicalDevice device, VkSurfaceKHR surface)
    {
        LENS_LOG_BEGIN(debug, "findQueueFamilies", device, surface);
        uint32_t count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
        std::vector<VkQueueFamilyProperties> families(count);
        vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families.data());

        std::optional<uint32_t> graphics;
        std::optional<uint32_t> present;

        for (uint32_t index = 0; index < count; ++index) {
            const bool canGraphics = (families[index].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
            VkBool32 canPresent = VK_TRUE; // without a surface there is nothing to present to
            if (surface != VK_NULL_HANDLE) {
                vkGetPhysicalDeviceSurfaceSupportKHR(device, index, surface, &canPresent);
            }

            if (canGraphics && canPresent == VK_TRUE) {
                LENS_RETURN(debug, "findQueueFamilies", QueueFamilyIndices{index, index}); // one family does both: the simplest case
            }
            if (canGraphics && !graphics) {
                graphics = index;
            }
            if (canPresent == VK_TRUE && !present) {
                present = index;
            }
        }

        if (graphics && present) {
            LENS_RETURN(debug, "findQueueFamilies", QueueFamilyIndices{*graphics, *present});
        }
        LENS_RETURN(debug, "findQueueFamilies", std::nullopt);
    }

} // Lens::Rhi::Vulkan

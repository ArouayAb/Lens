#pragma once

#include <vulkan/vulkan_core.h>
#include <cstdint>
#include <optional>

namespace Lens::Rhi::Vulkan {

    // A GPU exposes several "queue families" (groups of queues that accept different kinds of work).
    // We need one that can run graphics commands and one that can present to the window surface.
    struct QueueFamilyIndices {
        uint32_t graphics{0};
        uint32_t present{0};
    };

    // Returns nothing when the GPU cannot do both. Prefers a single family that can do both.
    [[nodiscard]] std::optional<QueueFamilyIndices> findQueueFamilies(VkPhysicalDevice device, VkSurfaceKHR surface);

} // Lens::Rhi::Vulkan

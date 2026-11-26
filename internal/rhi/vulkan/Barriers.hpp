#pragma once

#include <vulkan/vulkan_core.h>

namespace Lens::Rhi::Vulkan {

    // Describes a change of an image's layout (how its memory is arranged for a kind of use) and the
    // ordering between the work before and after it. Vulkan makes us say all of this explicitly.
    struct ImageBarrier {
        VkImage image{VK_NULL_HANDLE};
        VkImageAspectFlags aspect{VK_IMAGE_ASPECT_COLOR_BIT};
        VkImageLayout oldLayout{VK_IMAGE_LAYOUT_UNDEFINED};
        VkImageLayout newLayout{VK_IMAGE_LAYOUT_UNDEFINED};
        VkPipelineStageFlags2 srcStage{VK_PIPELINE_STAGE_2_NONE};  // work that must finish first
        VkAccessFlags2 srcAccess{VK_ACCESS_2_NONE};                // its memory writes that must become visible
        VkPipelineStageFlags2 dstStage{VK_PIPELINE_STAGE_2_NONE};  // work that must wait
        VkAccessFlags2 dstAccess{VK_ACCESS_2_NONE};                // its memory accesses that need the data
        uint32_t baseMipLevel{0};                                  // which mip levels the change applies to
        uint32_t levelCount{1};
        uint32_t baseArrayLayer{0};                                // which layers (the faces of a cube)
        uint32_t layerCount{1};
    };

    void transitionImage(VkCommandBuffer commandBuffer, const ImageBarrier& barrier);

} // Lens::Rhi::Vulkan

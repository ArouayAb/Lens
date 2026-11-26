#include "rhi/vulkan/Barriers.hpp"
#include "util/Log.hpp"

namespace Lens::Rhi::Vulkan {

    void transitionImage(VkCommandBuffer commandBuffer, const ImageBarrier& barrier)
    {
        LENS_LOG_BEGIN(trace, "transitionImage", commandBuffer, barrier);
        VkImageMemoryBarrier2 imageBarrier{};
        imageBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        imageBarrier.srcStageMask = barrier.srcStage;
        imageBarrier.srcAccessMask = barrier.srcAccess;
        imageBarrier.dstStageMask = barrier.dstStage;
        imageBarrier.dstAccessMask = barrier.dstAccess;
        imageBarrier.oldLayout = barrier.oldLayout;
        imageBarrier.newLayout = barrier.newLayout;
        imageBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        imageBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        imageBarrier.image = barrier.image;
        imageBarrier.subresourceRange.aspectMask = barrier.aspect;
        imageBarrier.subresourceRange.baseMipLevel = barrier.baseMipLevel;
        imageBarrier.subresourceRange.levelCount = barrier.levelCount;
        imageBarrier.subresourceRange.baseArrayLayer = barrier.baseArrayLayer;
        imageBarrier.subresourceRange.layerCount = barrier.layerCount;

        VkDependencyInfo dependency{};
        dependency.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dependency.imageMemoryBarrierCount = 1;
        dependency.pImageMemoryBarriers = &imageBarrier;
        vkCmdPipelineBarrier2(commandBuffer, &dependency);
        LENS_LOG_END(trace, "transitionImage");
    }

} // Lens::Rhi::Vulkan

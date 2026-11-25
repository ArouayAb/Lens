#pragma once

#include <vulkan/vulkan_core.h>
#include <vector>
#include <lens/rhi/vulkan/Device.hpp>
#include <lens/rhi/vulkan/VertexBuffer.hpp>
#include <lens/rhi/vulkan/VkUtils.hpp>

namespace Lens::Rhi::Vulkan {

    // What a frame draws into.
    struct FrameTarget {
        VkRenderPass renderPass;
        VkFramebuffer framebuffer;
        VkExtent2D extent;
    };

    // One command buffer per frame in flight. Command buffers hold the list of GPU commands for a frame.
    class CommandBuffers : Immovable {
    public:
        CommandBuffers(const Device& device, uint32_t count);
        ~CommandBuffers();

        [[nodiscard]] VkCommandBuffer at(uint32_t frame) const { return commandBuffers_.at(frame); }

        void record(uint32_t frame, const FrameTarget& target, VkPipeline pipeline, const VertexBuffer& vertexBuffer) const;

    private:
        VkDevice device_;
        VkCommandPool pool_{VK_NULL_HANDLE};
        std::vector<VkCommandBuffer> commandBuffers_;
    };

} // Lens::Rhi::Vulkan

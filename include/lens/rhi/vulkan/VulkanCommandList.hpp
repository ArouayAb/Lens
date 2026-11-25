#pragma once

#include <vulkan/vulkan_core.h>
#include <lens/rhi/CommandList.hpp>
#include <lens/rhi/vulkan/Device.hpp>

namespace Lens::Rhi::Vulkan {

    // Records into one Vulkan command buffer. The render target that owns the images points it at the
    // buffer and attachments of the current frame (bind), then hands it to the user.
    class VulkanCommandList final : public Rhi::CommandList {
    public:
        void bind(VkCommandBuffer commandBuffer, VkImageView colorView, VkImageView depthView, VkExtent2D extent);

        void beginRendering(const RenderingDesc& desc) override;
        void endRendering() override;
        void setPipeline(const Rhi::Pipeline& pipeline) override;
        void setBindGroup(uint32_t set, const Rhi::BindGroup& group) override;
        void pushConstants(const void* data, uint32_t size) override;
        void setVertexBuffer(const Rhi::Buffer& buffer) override;
        void setIndexBuffer(const Rhi::Buffer& buffer) override;
        void drawIndexed(uint32_t indexCount) override;

    private:
        VkCommandBuffer commandBuffer_{VK_NULL_HANDLE};
        VkImageView colorView_{VK_NULL_HANDLE};
        VkImageView depthView_{VK_NULL_HANDLE};
        VkExtent2D extent_{};
        VkPipelineLayout pipelineLayout_{VK_NULL_HANDLE}; // of the pipeline that is currently set
        VkShaderStageFlags pushStages_{0};
    };

} // Lens::Rhi::Vulkan

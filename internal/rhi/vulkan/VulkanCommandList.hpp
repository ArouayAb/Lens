#pragma once

#include <vulkan/vulkan_core.h>
#include "util/Log.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/vulkan/Device.hpp"
#include "rhi/vulkan/GpuTimer.hpp"

namespace Lens::Rhi::Vulkan {

    // Records into one Vulkan command buffer. The render target that owns the images points it at the
    // buffer and attachments of the current frame (bind), then hands it to the user.
    class VulkanCommandList final : public Rhi::CommandList {
    public:
        // With a `resolveView` the colour view is multisampled, and when rendering ends its samples are averaged into the resolve
        // view (the image that is shown or read back). The multisampled contents are not kept.
        void bind(VkCommandBuffer commandBuffer, VkImageView colorView, VkImageView depthView, VkExtent2D extent,
                  VkImageView resolveView = VK_NULL_HANDLE);

        // The device names regions for capture tools and the timer measures them; both are optional (null: regions do nothing).
        void setTools(const Device* device, GpuTimer* timer) {
            LENS_LOG_BEGIN(trace, "VulkanCommandList::setTools", device, timer); device_ = device; timer_ = timer;  LENS_LOG_END(trace, "VulkanCommandList::setTools"); }

        void beginRegion(const char* name) override;
        void endRegion() override;
        void beginRendering(const RenderingDesc& desc) override;
        void endRendering() override;
        void setPipeline(const Rhi::Pipeline& pipeline) override;
        void setBindGroup(uint32_t set, const Rhi::BindGroup& group) override;
        void pushConstants(const void* data, uint32_t size) override;
        void setVertexBuffer(const Rhi::Buffer& buffer) override;
        void setIndexBuffer(const Rhi::Buffer& buffer) override;
        void drawIndexed(uint32_t indexCount) override;
        void draw(uint32_t vertexCount) override;

    private:
        const Device* device_{nullptr};
        GpuTimer* timer_{nullptr};
        VkCommandBuffer commandBuffer_{VK_NULL_HANDLE};
        VkImageView colorView_{VK_NULL_HANDLE};
        VkImageView depthView_{VK_NULL_HANDLE};
        VkImageView resolveView_{VK_NULL_HANDLE};
        VkExtent2D extent_{};
        VkPipelineLayout pipelineLayout_{VK_NULL_HANDLE}; // of the pipeline that is currently set
        VkShaderStageFlags pushStages_{0};
    };

} // Lens::Rhi::Vulkan

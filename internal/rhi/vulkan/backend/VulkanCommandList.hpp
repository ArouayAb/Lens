#pragma once

#include <span>
#include <vulkan/vulkan_core.h>
#include "rhi/CommandList.hpp"
#include "rhi/vulkan/core/Device.hpp"
#include "rhi/vulkan/commands/GpuTimer.hpp"

namespace Lens::Rhi::Vulkan {

    class VulkanRenderTexture;

    // Records into one Vulkan command buffer. The render target that owns the images points it at the
    // buffer and attachments of the current frame (bind), then hands it to the user.
    class VulkanCommandList final : public Rhi::CommandList {
    public:
        void bind(VkCommandBuffer commandBuffer, VkImageView colorView, VkImageView depthView, VkExtent2D extent);

        // The device names regions for capture tools and the timer measures them; both are optional (null: regions do nothing).
        void setTools(const Device* device, GpuTimer* timer)
        {
            device_ = device;
            timer_ = timer;
        }

        void beginRegion(const char* name) override;
        void endRegion() override;
        void beginRendering(const RenderingDesc& desc) override;
        void beginRendering(Rhi::RenderTexture& target, const RenderingDesc& desc) override;
        void beginRendering(Rhi::RenderTexture& target, uint32_t face, uint32_t mip, const RenderingDesc& desc) override;
        void endRendering() override;
        void setViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height) override;
        void setPipeline(const Rhi::Pipeline& pipeline) override;
        void setBindGroup(uint32_t set, const Rhi::BindGroup& group) override;
        void pushConstants(const void* data, uint32_t size) override;
        void setVertexBuffer(const Rhi::Buffer& buffer) override;
        void setIndexBuffer(const Rhi::Buffer& buffer) override;
        void setInstanceBuffer(const Rhi::Buffer& buffer) override;
        void drawIndexed(uint32_t indexCount) override;
        void drawIndexedInstanced(uint32_t indexCount, uint32_t instanceCount, uint32_t firstInstance) override;
        void draw(uint32_t vertexCount) override;
        void drawInstanced(uint32_t vertexCount, uint32_t instanceCount, uint32_t firstInstance) override;
        void copyToBuffer(const Rhi::RenderTexture& source, Rhi::Buffer& destination) override;

    private:
        const Device* device_{nullptr};
        GpuTimer* timer_{nullptr};
        VkCommandBuffer commandBuffer_{VK_NULL_HANDLE};
        VkImageView colorView_{VK_NULL_HANDLE};
        VkImageView depthView_{VK_NULL_HANDLE};
        VkExtent2D extent_{};
        // Starts a pass with these attachments (a null `resolveView` means no anti-aliasing, a null `depthView` no depth).
        void beginPass(VkImageView colorView, VkImageView resolveView, VkImageView depthView, VkExtent2D extent, const RenderingDesc& desc,
                       bool keepDepth = false, std::span<const VkImageView> extraViews = {});

        uint32_t drawingFace_{0};                         // when the pass draws into one face and mip level of a cube
        uint32_t drawingMip_{0};
        bool passOpen_{false};                            // between beginRendering and endRendering
        const VulkanRenderTexture* drawingInto_{nullptr}; // the render texture of the pass that is open, if it draws into one
        VkPipelineLayout pipelineLayout_{VK_NULL_HANDLE}; // of the pipeline that is currently set
        VkShaderStageFlags pushStages_{0};
    };

} // Lens::Rhi::Vulkan

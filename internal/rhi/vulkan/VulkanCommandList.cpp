#include "rhi/vulkan/VulkanCommandList.hpp"
#include "util/Log.hpp"

#include <stdexcept>
#include "rhi/vulkan/VulkanResources.hpp"

namespace Lens::Rhi::Vulkan {

    namespace {

        template<typename Concrete, typename Interface>
        const Concrete& expect(const Interface& object)
        {
            LENS_LOG_BEGIN(debug, "expect");
            const auto* concrete = dynamic_cast<const Concrete*>(&object);
            if (concrete == nullptr) {
                throw std::invalid_argument("A resource from a different graphics backend was passed to the Vulkan backend");
            }
            LENS_RETURN(debug, "expect", *concrete);
        }

    } // namespace

    void VulkanCommandList::bind(VkCommandBuffer commandBuffer, VkImageView colorView, VkImageView depthView, VkExtent2D extent,
                                 VkImageView resolveView)
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::bind", commandBuffer, colorView, depthView, extent, resolveView);
        commandBuffer_ = commandBuffer;
        colorView_ = colorView;
        depthView_ = depthView;
        resolveView_ = resolveView;
        extent_ = extent;
        pipelineLayout_ = VK_NULL_HANDLE;
        LENS_LOG_END(trace, "VulkanCommandList::bind");
    }

    void VulkanCommandList::beginRegion(const char* name)
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::beginRegion", name);
        if (device_ != nullptr) device_->beginLabel(commandBuffer_, name);
        if (timer_ != nullptr) timer_->begin(commandBuffer_, name);
        LENS_LOG_END(trace, "VulkanCommandList::beginRegion");
    }

    void VulkanCommandList::endRegion()
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::endRegion");
        if (timer_ != nullptr) timer_->end(commandBuffer_);
        if (device_ != nullptr) device_->endLabel(commandBuffer_);
        LENS_LOG_END(trace, "VulkanCommandList::endRegion");
    }

    void VulkanCommandList::beginRendering(const RenderingDesc& desc)
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::beginRendering", desc);
        VkRenderingAttachmentInfo colorAttachment{};
        colorAttachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        colorAttachment.imageView = colorView_;
        colorAttachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        if (resolveView_ != VK_NULL_HANDLE) {
            // Multisampled: average the samples of every pixel into the image that is shown, and do not keep the samples.
            colorAttachment.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
            colorAttachment.resolveImageView = resolveView_;
            colorAttachment.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        }
        colorAttachment.clearValue.color = {{desc.clearColor[0], desc.clearColor[1], desc.clearColor[2], desc.clearColor[3]}};

        VkRenderingAttachmentInfo depthAttachment{};
        depthAttachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        depthAttachment.imageView = depthView_;
        depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depthAttachment.clearValue.depthStencil = {desc.clearDepth, 0};

        VkRenderingInfo renderingInfo{};
        renderingInfo.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        renderingInfo.renderArea.extent = extent_;
        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = 1;
        renderingInfo.pColorAttachments = &colorAttachment;
        renderingInfo.pDepthAttachment = &depthAttachment;
        vkCmdBeginRendering(commandBuffer_, &renderingInfo);

        // The viewport and scissor cover the whole target.
        VkViewport viewport{};
        viewport.width = static_cast<float>(extent_.width);
        viewport.height = static_cast<float>(extent_.height);
        viewport.maxDepth = 1.0f;
        vkCmdSetViewport(commandBuffer_, 0, 1, &viewport);
        VkRect2D scissor{};
        scissor.extent = extent_;
        vkCmdSetScissor(commandBuffer_, 0, 1, &scissor);
        LENS_LOG_END(trace, "VulkanCommandList::beginRendering");
    }

    void VulkanCommandList::endRendering()
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::endRendering");
        vkCmdEndRendering(commandBuffer_);
        LENS_LOG_END(trace, "VulkanCommandList::endRendering");
    }

    void VulkanCommandList::setPipeline(const Rhi::Pipeline& pipeline)
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::setPipeline", pipeline);
        const VulkanPipeline& vulkanPipeline = expect<VulkanPipeline>(pipeline);
        vkCmdBindPipeline(commandBuffer_, VK_PIPELINE_BIND_POINT_GRAPHICS, vulkanPipeline.native());
        pipelineLayout_ = vulkanPipeline.layout();
        pushStages_ = vulkanPipeline.pushStages();
        LENS_LOG_END(trace, "VulkanCommandList::setPipeline");
    }

    void VulkanCommandList::setBindGroup(uint32_t set, const Rhi::BindGroup& group)
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::setBindGroup", set, group);
        const VkDescriptorSet descriptorSet = expect<VulkanBindGroup>(group).native();
        vkCmdBindDescriptorSets(commandBuffer_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, set, 1, &descriptorSet, 0, nullptr);
        LENS_LOG_END(trace, "VulkanCommandList::setBindGroup");
    }

    void VulkanCommandList::pushConstants(const void* data, uint32_t size)
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::pushConstants", data, size);
        vkCmdPushConstants(commandBuffer_, pipelineLayout_, pushStages_, 0, size, data);
        LENS_LOG_END(trace, "VulkanCommandList::pushConstants");
    }

    void VulkanCommandList::setVertexBuffer(const Rhi::Buffer& buffer)
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::setVertexBuffer", buffer);
        const VkBuffer vertexBuffers[] = {expect<VulkanBuffer>(buffer).native().handle()};
        const VkDeviceSize offsets[] = {0};
        vkCmdBindVertexBuffers(commandBuffer_, 0, 1, vertexBuffers, offsets);
        LENS_LOG_END(trace, "VulkanCommandList::setVertexBuffer");
    }

    void VulkanCommandList::setIndexBuffer(const Rhi::Buffer& buffer)
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::setIndexBuffer", buffer);
        vkCmdBindIndexBuffer(commandBuffer_, expect<VulkanBuffer>(buffer).native().handle(), 0, VK_INDEX_TYPE_UINT32);
        LENS_LOG_END(trace, "VulkanCommandList::setIndexBuffer");
    }

    void VulkanCommandList::draw(uint32_t vertexCount)
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::draw", vertexCount);
        vkCmdDraw(commandBuffer_, vertexCount, 1, 0, 0);
        LENS_LOG_END(trace, "VulkanCommandList::draw");
    }

    void VulkanCommandList::drawIndexed(uint32_t indexCount)
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::drawIndexed", indexCount);
        vkCmdDrawIndexed(commandBuffer_, indexCount, 1, 0, 0, 0);
        LENS_LOG_END(trace, "VulkanCommandList::drawIndexed");
    }

} // Lens::Rhi::Vulkan

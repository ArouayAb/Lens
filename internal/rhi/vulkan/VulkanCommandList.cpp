#include "rhi/vulkan/VulkanCommandList.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <stdexcept>
#include "rhi/vulkan/Barriers.hpp"
#include "rhi/vulkan/VulkanRenderTexture.hpp"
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

    void VulkanCommandList::bind(VkCommandBuffer commandBuffer, VkImageView colorView, VkImageView depthView, VkExtent2D extent)
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::bind", commandBuffer, colorView, depthView, extent);
        commandBuffer_ = commandBuffer;
        colorView_ = colorView;
        depthView_ = depthView;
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

    void VulkanCommandList::beginPass(VkImageView colorView, VkImageView resolveView, VkImageView depthView, VkExtent2D extent, const RenderingDesc& desc,
                                      bool keepDepth)
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::beginPass", colorView, resolveView, depthView, extent, desc, keepDepth);
        VkRenderingAttachmentInfo colorAttachment{};
        colorAttachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        colorAttachment.imageView = colorView;
        colorAttachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        if (resolveView != VK_NULL_HANDLE) {
            // Multisampled: average the samples of every pixel into the image that is shown, and do not keep the samples.
            colorAttachment.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
            colorAttachment.resolveImageView = resolveView;
            colorAttachment.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        }
        colorAttachment.clearValue.color = {{desc.clearColor[0], desc.clearColor[1], desc.clearColor[2], desc.clearColor[3]}};

        VkRenderingAttachmentInfo depthAttachment{};
        depthAttachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        depthAttachment.imageView = depthView;
        depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAttachment.storeOp = keepDepth ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE; // a depth texture is read afterwards
        depthAttachment.clearValue.depthStencil = {desc.clearDepth, 0};

        VkRenderingInfo renderingInfo{};
        renderingInfo.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        renderingInfo.renderArea.extent = extent;
        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = colorView != VK_NULL_HANDLE ? 1u : 0u; // none in a depth-only pass
        renderingInfo.pColorAttachments = &colorAttachment;
        renderingInfo.pDepthAttachment = depthView != VK_NULL_HANDLE ? &depthAttachment : nullptr;
        vkCmdBeginRendering(commandBuffer_, &renderingInfo);

        // The viewport and scissor cover the whole target.
        VkViewport viewport{};
        viewport.width = static_cast<float>(extent.width);
        viewport.height = static_cast<float>(extent.height);
        viewport.maxDepth = 1.0f;
        vkCmdSetViewport(commandBuffer_, 0, 1, &viewport);
        VkRect2D scissor{};
        scissor.extent = extent;
        vkCmdSetScissor(commandBuffer_, 0, 1, &scissor);
        LENS_LOG_END(trace, "VulkanCommandList::beginPass");
    }

    void VulkanCommandList::beginRendering(const RenderingDesc& desc)
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::beginRendering", desc);
        drawingInto_ = nullptr;
        beginPass(colorView_, VK_NULL_HANDLE, depthView_, extent_, desc);
        LENS_LOG_END(trace, "VulkanCommandList::beginRendering");
    }

    void VulkanCommandList::beginRendering(Rhi::RenderTexture& target, const RenderingDesc& desc)
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::beginRendering", target, desc);
        const auto* texture = dynamic_cast<const VulkanRenderTexture*>(&target);
        if (texture == nullptr) throw std::invalid_argument("A render texture from a different graphics backend was passed to the Vulkan backend");
        if (texture->isCube()) throw std::invalid_argument("A cube texture is drawn into one face and mip level at a time");

        // What the pass writes is cleared first, so nothing of the old contents is needed: the images go from "whatever they were" (undefined)
        // to the attachment layout. The source side of each barrier is everything before it in the queue, which also orders this pass after the
        // passes of earlier frames that still read the texture.
        const VkPipelineStageFlags2 anything = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        const VkAccessFlags2 anyAccess = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
        const auto toColorAttachment = [&](const Image& image) {
            transitionImage(commandBuffer_, {image.handle(), VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                             anything, anyAccess, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                             VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT});
        };
        if (texture->color() != nullptr) toColorAttachment(*texture->color());
        if (texture->multisampled() != nullptr) toColorAttachment(*texture->multisampled());
        if (texture->depth() != nullptr) {
            transitionImage(commandBuffer_, {texture->depth()->handle(), VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                                             VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, anything, anyAccess,
                                             VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                                             VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT});
        }

        drawingInto_ = texture;
        const VkExtent2D size{texture->extent().width, texture->extent().height};
        const VkImageView depthView = texture->depth() != nullptr ? texture->depth()->view() : VK_NULL_HANDLE;
        if (texture->color() == nullptr) {
            beginPass(VK_NULL_HANDLE, VK_NULL_HANDLE, depthView, size, desc, /*keepDepth=*/true); // a depth texture
        } else if (texture->multisampled() != nullptr) {
            beginPass(texture->multisampled()->view(), texture->color()->view(), depthView, size, desc);
        } else {
            beginPass(texture->color()->view(), VK_NULL_HANDLE, depthView, size, desc);
        }
        LENS_LOG_END(trace, "VulkanCommandList::beginRendering");
    }

    void VulkanCommandList::beginRendering(Rhi::RenderTexture& target, uint32_t face, uint32_t mip, const RenderingDesc& desc)
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::beginRendering", target, face, mip, desc);
        const auto* texture = dynamic_cast<const VulkanRenderTexture*>(&target);
        if (texture == nullptr) throw std::invalid_argument("A render texture from a different graphics backend was passed to the Vulkan backend");
        if (!texture->isCube()) {
            if (face != 0 || mip != 0) throw std::invalid_argument("Only a cube texture has faces and mip levels");
            beginRendering(target, desc);
            LENS_RETURN_VOID(trace, "VulkanCommandList::beginRendering");
        }
        if (face >= 6 || mip >= texture->mipLevels()) throw std::invalid_argument("A cube texture has six faces, and the mip levels it was made with");

        // The face and level that is drawn into (and cleared) goes from "whatever it was" to the attachment layout.
        transitionImage(commandBuffer_, {texture->readImage().handle(), VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                                         VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                                         VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                         VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, mip, 1, face, 1});
        drawingInto_ = texture;
        drawingFace_ = face;
        drawingMip_ = mip;
        const uint32_t width = std::max(1u, texture->extent().width >> mip);
        const uint32_t height = std::max(1u, texture->extent().height >> mip);
        beginPass(texture->faceView(face, mip), VK_NULL_HANDLE, VK_NULL_HANDLE, {width, height}, desc);
        LENS_LOG_END(trace, "VulkanCommandList::beginRendering");
    }

    void VulkanCommandList::endRendering()
    {
        LENS_LOG_BEGIN(trace, "VulkanCommandList::endRendering");
        vkCmdEndRendering(commandBuffer_);
        if (drawingInto_ != nullptr) {
            // The texture is done: what the pass wrote becomes readable by fragment shaders in the passes that follow.
            if (drawingInto_->isCube()) {
                transitionImage(commandBuffer_, {drawingInto_->readImage().handle(), VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                                 VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                                                 VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, drawingMip_, 1, drawingFace_, 1});
            } else if (drawingInto_->color() != nullptr) {
                transitionImage(commandBuffer_, {drawingInto_->color()->handle(), VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                                 VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                                                 VK_ACCESS_2_SHADER_SAMPLED_READ_BIT});
            } else {
                // A depth texture: its depth was written by the depth tests, and is read by fragment shaders next.
                transitionImage(commandBuffer_, {drawingInto_->depth()->handle(), VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                                                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                                 VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                                                 VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                                                 VK_ACCESS_2_SHADER_SAMPLED_READ_BIT});
            }
            drawingInto_ = nullptr;
        }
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

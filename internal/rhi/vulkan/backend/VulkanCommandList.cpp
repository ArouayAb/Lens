#include "rhi/vulkan/backend/VulkanCommandList.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>
#include "rhi/vulkan/commands/Barriers.hpp"
#include "rhi/vulkan/backend/VulkanRenderTexture.hpp"
#include "rhi/vulkan/backend/VulkanResources.hpp"

namespace Lens::Rhi::Vulkan {

    namespace {

        template<typename Concrete, typename Interface>
        const Concrete& expect(const Interface& object)
        {
            const auto* concrete = dynamic_cast<const Concrete*>(&object);
            if (concrete == nullptr) {
                throw std::invalid_argument("A resource from a different graphics backend was passed to the Vulkan backend");
            }
            return *concrete;
        }

    } // namespace

    void VulkanCommandList::bind(VkCommandBuffer commandBuffer, VkImageView colorView, VkImageView depthView, VkExtent2D extent)
    {
        commandBuffer_ = commandBuffer;
        colorView_ = colorView;
        depthView_ = depthView;
        extent_ = extent;
        pipelineLayout_ = VK_NULL_HANDLE;
    }

    void VulkanCommandList::beginRegion(const char* name)
    {
        if (device_ != nullptr) device_->beginLabel(commandBuffer_, name);
        if (timer_ != nullptr) timer_->begin(commandBuffer_, name);
    }

    void VulkanCommandList::endRegion()
    {
        if (timer_ != nullptr) timer_->end(commandBuffer_);
        if (device_ != nullptr) device_->endLabel(commandBuffer_);
    }

    void VulkanCommandList::beginPass(VkImageView colorView, VkImageView resolveView, VkImageView depthView, VkExtent2D extent, const RenderingDesc& desc,
                                      bool keepDepth, std::span<const VkImageView> extraViews)
    {
        passOpen_ = true;
        VkRenderingAttachmentInfo colorAttachment{};
        colorAttachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        colorAttachment.imageView = colorView;
        colorAttachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAttachment.loadOp = desc.keepColor ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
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
        // The colour image and then the extra ones, all cleared to zero (the first to the colour asked for), all kept.
        std::array<VkRenderingAttachmentInfo, 1 + maxExtraColorAttachments> colorAttachments{};
        colorAttachments[0] = colorAttachment;
        uint32_t colorCount = colorView != VK_NULL_HANDLE ? 1u : 0u; // none in a depth-only pass
        for (const VkImageView extra : extraViews) {
            VkRenderingAttachmentInfo& attachment = colorAttachments.at(colorCount++);
            attachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            attachment.imageView = extra;
            attachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            attachment.loadOp = desc.keepColor ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
            attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            attachment.clearValue.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
        }
        renderingInfo.colorAttachmentCount = colorCount;
        renderingInfo.pColorAttachments = colorAttachments.data();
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
    }

    void VulkanCommandList::setViewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
    {
        if (width == 0 || height == 0) throw std::invalid_argument("setViewport needs a rectangle with some size");
        VkViewport viewport{};
        viewport.x = static_cast<float>(x);
        viewport.y = static_cast<float>(y);
        viewport.width = static_cast<float>(width);
        viewport.height = static_cast<float>(height);
        viewport.maxDepth = 1.0f;
        vkCmdSetViewport(commandBuffer_, 0, 1, &viewport);
        VkRect2D scissor{};
        scissor.offset = {static_cast<int32_t>(x), static_cast<int32_t>(y)};
        scissor.extent = {width, height};
        vkCmdSetScissor(commandBuffer_, 0, 1, &scissor);
    }

    void VulkanCommandList::beginRendering(const RenderingDesc& desc)
    {
        if (desc.keepColor) throw std::invalid_argument("Only a render texture can be drawn over: a frame's own image is cleared");
        drawingInto_ = nullptr;
        beginPass(colorView_, VK_NULL_HANDLE, depthView_, extent_, desc);
    }

    void VulkanCommandList::beginRendering(Rhi::RenderTexture& target, const RenderingDesc& desc)
    {
        const auto* texture = dynamic_cast<const VulkanRenderTexture*>(&target);
        if (texture == nullptr) throw std::invalid_argument("A render texture from a different graphics backend was passed to the Vulkan backend");
        if (texture->isCube()) throw std::invalid_argument("A cube texture is drawn into one face and mip level at a time");
        if (desc.keepColor && (texture->samples() != 1 || texture->color() == nullptr)) throw std::invalid_argument("Only a render texture of one sample and a colour image can be drawn over");

        // What the pass writes is cleared first (unless it is kept), so nothing of the old contents is needed: the images go from "whatever they were" (undefined)
        // to the attachment layout. The source side of each barrier is everything before it in the queue, which also orders this pass after the
        // passes of earlier frames that still read the texture.
        const VkPipelineStageFlags2 anything = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        const VkAccessFlags2 anyAccess = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
        // A texture that is drawn over was left readable by the pass before: that is the layout it comes from.
        const VkImageLayout colorBefore = desc.keepColor ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
        const auto toColorAttachment = [&](const Image& image) {
            transitionImage(commandBuffer_, {image.handle(), VK_IMAGE_ASPECT_COLOR_BIT, colorBefore, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                             anything, anyAccess, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                             VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT});
        };
        if (texture->color() != nullptr) toColorAttachment(*texture->color());
        std::array<VkImageView, maxExtraColorAttachments> extraViews{};
        for (uint32_t i = 0; i < texture->extraColorCount(); ++i) {
            toColorAttachment(texture->extraColor(i));
            extraViews[i] = texture->extraColor(i).view();
        }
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
            beginPass(texture->color()->view(), VK_NULL_HANDLE, depthView, size, desc, false, std::span<const VkImageView>(extraViews.data(), texture->extraColorCount()));
        }
    }

    void VulkanCommandList::beginRendering(Rhi::RenderTexture& target, uint32_t face, uint32_t mip, const RenderingDesc& desc)
    {
        const auto* texture = dynamic_cast<const VulkanRenderTexture*>(&target);
        if (texture == nullptr) throw std::invalid_argument("A render texture from a different graphics backend was passed to the Vulkan backend");
        if (!texture->isCube()) {
            if (face != 0 || mip != 0) throw std::invalid_argument("Only a cube texture has faces and mip levels");
            beginRendering(target, desc);
            return;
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
    }

    void VulkanCommandList::endRendering()
    {
        vkCmdEndRendering(commandBuffer_);
        passOpen_ = false;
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
                for (uint32_t i = 0; i < drawingInto_->extraColorCount(); ++i) {
                    transitionImage(commandBuffer_, {drawingInto_->extraColor(i).handle(), VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                                                     VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                                                     VK_ACCESS_2_SHADER_SAMPLED_READ_BIT});
                }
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
    }

    void VulkanCommandList::setPipeline(const Rhi::Pipeline& pipeline)
    {
        const VulkanPipeline& vulkanPipeline = expect<VulkanPipeline>(pipeline);
        vkCmdBindPipeline(commandBuffer_, VK_PIPELINE_BIND_POINT_GRAPHICS, vulkanPipeline.native());
        pipelineLayout_ = vulkanPipeline.layout();
        pushStages_ = vulkanPipeline.pushStages();
    }

    void VulkanCommandList::setBindGroup(uint32_t set, const Rhi::BindGroup& group)
    {
        const VkDescriptorSet descriptorSet = expect<VulkanBindGroup>(group).native();
        vkCmdBindDescriptorSets(commandBuffer_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout_, set, 1, &descriptorSet, 0, nullptr);
    }

    void VulkanCommandList::pushConstants(const void* data, uint32_t size)
    {
        vkCmdPushConstants(commandBuffer_, pipelineLayout_, pushStages_, 0, size, data);
    }

    void VulkanCommandList::setVertexBuffer(const Rhi::Buffer& buffer)
    {
        const VkBuffer vertexBuffers[] = {expect<VulkanBuffer>(buffer).native().handle()};
        const VkDeviceSize offsets[] = {0};
        vkCmdBindVertexBuffers(commandBuffer_, 0, 1, vertexBuffers, offsets);
    }

    void VulkanCommandList::setInstanceBuffer(const Rhi::Buffer& buffer)
    {
        const VkBuffer instanceBuffers[] = {expect<VulkanBuffer>(buffer).native().handle()};
        const VkDeviceSize offsets[] = {0};
        vkCmdBindVertexBuffers(commandBuffer_, 1, 1, instanceBuffers, offsets);
    }

    void VulkanCommandList::setIndexBuffer(const Rhi::Buffer& buffer)
    {
        vkCmdBindIndexBuffer(commandBuffer_, expect<VulkanBuffer>(buffer).native().handle(), 0, VK_INDEX_TYPE_UINT32);
    }

    void VulkanCommandList::draw(uint32_t vertexCount)
    {
        vkCmdDraw(commandBuffer_, vertexCount, 1, 0, 0);
    }

    void VulkanCommandList::drawInstanced(uint32_t vertexCount, uint32_t instanceCount, uint32_t firstInstance)
    {
        vkCmdDraw(commandBuffer_, vertexCount, instanceCount, 0, firstInstance);
    }

    void VulkanCommandList::copyToBuffer(const Rhi::RenderTexture& source, Rhi::Buffer& destination)
    {
        const VulkanRenderTexture& texture = expect<VulkanRenderTexture>(source);
        const VulkanBuffer& buffer = expect<VulkanBuffer>(destination);
        const Image* color = texture.color();
        const uint32_t pixelBytes = bytesPerPixel(texture.colorFormat());
        if (passOpen_) throw std::logic_error("copyToBuffer must be called outside a pass");
        if (color == nullptr || texture.isCube() || texture.samples() != 1 || pixelBytes == 0) throw std::invalid_argument("copyToBuffer needs a flat, single-sample colour texture of an uncompressed format");
        if (!buffer.isReadable()) throw std::invalid_argument("copyToBuffer needs a CpuReadable buffer");
        const Rhi::Extent size = texture.extent();
        if (buffer.size() < static_cast<uint64_t>(size.width) * size.height * pixelBytes) throw std::invalid_argument("copyToBuffer: the buffer is too small for the texture");

        // Shaders read the texture; for the copy it is a transfer source, and then it goes back to being read by shaders.
        transitionImage(commandBuffer_, {color->handle(), VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                         VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT});
        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {size.width, size.height, 1};
        vkCmdCopyImageToBuffer(commandBuffer_, color->handle(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buffer.native().handle(), 1, &region);
        transitionImage(commandBuffer_, {color->handle(), VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                                         VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT});
        // The write into the buffer reaches the CPU when the frame's fence is signalled; no barrier is needed for that.
    }

    void VulkanCommandList::drawIndexed(uint32_t indexCount)
    {
        vkCmdDrawIndexed(commandBuffer_, indexCount, 1, 0, 0, 0);
    }

    void VulkanCommandList::drawIndexedInstanced(uint32_t indexCount, uint32_t instanceCount, uint32_t firstInstance)
    {
        vkCmdDrawIndexed(commandBuffer_, indexCount, instanceCount, 0, 0, firstInstance);
    }

} // Lens::Rhi::Vulkan

#include "rhi/vulkan/VulkanOffscreenTarget.hpp"
#include "util/Log.hpp"

#include <stdexcept>
#include "rhi/vulkan/Barriers.hpp"
#include "rhi/vulkan/Buffer.hpp"

namespace Lens::Rhi::Vulkan {

    VulkanOffscreenTarget::VulkanOffscreenTarget(const Device& device, const Allocator& allocator, Rhi::Extent extent, uint32_t samples) :
        device_(device),
        allocator_(allocator),
        extent_(extent),
        samples_(samples),
        commandBuffers_(device, framesInFlight_),
        gpuTimer_(device, framesInFlight_)
    {
        LENS_LOG_BEGIN(info, "VulkanOffscreenTarget::VulkanOffscreenTarget", device, allocator, extent, samples);
        commandList_.setTools(&device_, &gpuTimer_);
        if (extent.width == 0 || extent.height == 0) {
            throw std::invalid_argument("An offscreen target needs a size");
        }

        const VkExtent2D size{extent.width, extent.height};
        color_ = std::make_unique<Image>(allocator, device, ImageInfo{
            size, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT});
        const auto sampleFlag = static_cast<VkSampleCountFlagBits>(samples_); // the flag values are the counts
        for (uint32_t i = 0; i < framesInFlight_; ++i) {
            depthImages_.push_back(std::make_unique<Image>(allocator, device, ImageInfo{
                size, device.depthFormat(), VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT, 1, sampleFlag}));
            if (samples_ > 1) {
                multisampledColor_.push_back(std::make_unique<Image>(allocator, device, ImageInfo{
                    size, VK_FORMAT_R8G8B8A8_SRGB, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT, 1, sampleFlag}));
            }
        }
        sync_ = std::make_unique<Synchronization>(device, 1, framesInFlight_);
        LENS_LOG_END(info, "VulkanOffscreenTarget::VulkanOffscreenTarget");
    }

    VulkanOffscreenTarget::~VulkanOffscreenTarget()
    {
        LENS_LOG_BEGIN(info, "VulkanOffscreenTarget::~VulkanOffscreenTarget");
        vkDeviceWaitIdle(device_.handle());
        LENS_LOG_END(info, "VulkanOffscreenTarget::~VulkanOffscreenTarget");
    }

    Rhi::CommandList* VulkanOffscreenTarget::beginFrame()
    {
        LENS_LOG_BEGIN(trace, "VulkanOffscreenTarget::beginFrame");
        if (frameOpen_) {
            throw std::logic_error("beginFrame called twice without endFrame");
        }

        const VkDevice device = device_.handle();
        const VkFence fence = sync_->inFlightFence(currentFrame_);
        LENS_VK_CHECK(vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX));
        LENS_VK_CHECK(vkResetFences(device, 1, &fence));

        const VkCommandBuffer commandBuffer = commandBuffers_.begin(currentFrame_);
        gpuTimer_.beginFrame(commandBuffer, currentFrame_);
        const Image& depth = *depthImages_[currentFrame_];

        // The single colour image is reused by every frame: wait for the previous frame's work on it first.
        transitionImage(commandBuffer, {
            color_->handle(), VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT});
        transitionImage(commandBuffer, {
            depth.handle(), VK_IMAGE_ASPECT_DEPTH_BIT,
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT});

        if (samples_ > 1) {
            // Draw into the multisampled image; the single-sample image above receives the averaged result.
            const Image& multisampled = *multisampledColor_[currentFrame_];
            transitionImage(commandBuffer, {
                multisampled.handle(), VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT});
            commandList_.bind(commandBuffer, multisampled.view(), depth.view(), {extent_.width, extent_.height}, color_->view());
        } else {
            commandList_.bind(commandBuffer, color_->view(), depth.view(), {extent_.width, extent_.height});
        }
        frameOpen_ = true;
        LENS_RETURN(trace, "VulkanOffscreenTarget::beginFrame", &commandList_);
    }

    void VulkanOffscreenTarget::endFrame()
    {
        LENS_LOG_BEGIN(trace, "VulkanOffscreenTarget::endFrame");
        if (!frameOpen_) {
            LENS_RETURN_VOID(trace, "VulkanOffscreenTarget::endFrame");
        }
        frameOpen_ = false;

        const VkCommandBuffer commandBuffer = commandBuffers_.at(currentFrame_);

        // Leave the image ready to be copied out by readback().
        transitionImage(commandBuffer, {
            color_->handle(), VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT});
        commandBuffers_.end(currentFrame_);

        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &commandBuffer;
        LENS_VK_CHECK(vkQueueSubmit(device_.graphicsQueue(), 1, &submitInfo, sync_->inFlightFence(currentFrame_)));

        hasFinishedFrame_ = true;
        currentFrame_ = (currentFrame_ + 1) % framesInFlight_;
        LENS_LOG_END(trace, "VulkanOffscreenTarget::endFrame");
    }

    ImageData VulkanOffscreenTarget::readback()
    {
        LENS_LOG_BEGIN(debug, "VulkanOffscreenTarget::readback");
        if (!hasFinishedFrame_ || frameOpen_) {
            throw std::logic_error("readback needs a finished frame: call endFrame() first");
        }
        device_.waitIdle();

        const VkDeviceSize byteCount = static_cast<VkDeviceSize>(extent_.width) * extent_.height * 4;
        Buffer destination(allocator_, byteCount, VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::HostReadable);

        // The colour image was left in TRANSFER_SRC layout by endFrame().
        device_.immediateSubmit([&](VkCommandBuffer commandBuffer) {
            VkBufferImageCopy region{};
            region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            region.imageSubresource.layerCount = 1;
            region.imageExtent = {extent_.width, extent_.height, 1};
            vkCmdCopyImageToBuffer(commandBuffer, color_->handle(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                   destination.handle(), 1, &region);
        });

        ImageData image{extent_.width, extent_.height, std::vector<uint8_t>(static_cast<size_t>(byteCount))};
        destination.read(image.pixels.data(), byteCount);
        { LENS_LOG_END(debug, "VulkanOffscreenTarget::readback", image); return image; }
    }

} // Lens::Rhi::Vulkan

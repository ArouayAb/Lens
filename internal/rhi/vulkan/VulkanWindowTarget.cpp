#include "rhi/vulkan/VulkanWindowTarget.hpp"
#include "util/Log.hpp"

#include <chrono>
#include <iostream>
#include <utility>
#include "rhi/vulkan/Barriers.hpp"
#include "rhi/vulkan/SwapchainSupportDetails.hpp"
#include "rhi/vulkan/VulkanResources.hpp"

namespace Lens::Rhi::Vulkan {

    VulkanWindowTarget::VulkanWindowTarget(const Surface& surface, const Device& device, const Allocator& allocator,
                                           Rhi::NativeWindow window) :
        surface_(surface),
        device_(device),
        allocator_(allocator),
        window_(std::move(window)),
        commandBuffers_(device, framesInFlight_),
        gpuTimer_(device, framesInFlight_),
        lastWindowSize_(window_.framebufferSize())
    {
        LENS_LOG_BEGIN(info, "VulkanWindowTarget::VulkanWindowTarget", surface, device, allocator, window);
        commandList_.setTools(&device_, &gpuTimer_);
        supportedVsync_ = Swapchain::supportedVsyncModes(SwapchainSupportDetails::query(device_.physical(), surface_.handle()).presentModes);
        swapchain_ = std::make_unique<Swapchain>(surface_, device_, lastWindowSize_, vsync_);
        createSwapchainResources();
        LENS_LOG_END(info, "VulkanWindowTarget::VulkanWindowTarget");
    }

    void VulkanWindowTarget::setSamples(uint32_t samples)
    {
        LENS_LOG_BEGIN(debug, "VulkanWindowTarget::setSamples", samples);
        if ((device_.sampleCounts() & samples) == 0 || (samples & (samples - 1)) != 0) {
            throw std::invalid_argument("This GPU cannot anti-alias with " + std::to_string(samples) + " samples");
        }
        if (samples != samples_) {
            samples_ = samples;
            samplesChanged_ = true;
        }
        LENS_LOG_END(debug, "VulkanWindowTarget::setSamples");
    }

    void VulkanWindowTarget::setVsync(Rhi::VsyncMode mode)
    {
        LENS_LOG_BEGIN(debug, "VulkanWindowTarget::setVsync", mode);
        // A mode this surface does not offer is replaced by On, which every surface has.
        if ((supportedVsync_ & Rhi::vsyncBit(mode)) == 0) {
            mode = Rhi::VsyncMode::On;
        }
        if (mode != vsync_) {
            vsync_ = mode;
            vsyncChanged_ = true;
        }
        LENS_LOG_END(debug, "VulkanWindowTarget::setVsync");
    }

    VulkanWindowTarget::~VulkanWindowTarget()
    {
        LENS_LOG_BEGIN(info, "VulkanWindowTarget::~VulkanWindowTarget");
        // The GPU may still be working on the last frames; wait before anything is destroyed.
        vkDeviceWaitIdle(device_.handle());
        LENS_LOG_END(info, "VulkanWindowTarget::~VulkanWindowTarget");
    }

    Rhi::Extent VulkanWindowTarget::extent() const
    {
        LENS_LOG_BEGIN(debug, "VulkanWindowTarget::extent");
        LENS_RETURN(debug, "VulkanWindowTarget::extent", Rhi::Extent{swapchain_->extent().width, swapchain_->extent().height});
    }

    Rhi::Format VulkanWindowTarget::colorFormat() const
    {
        LENS_LOG_BEGIN(debug, "VulkanWindowTarget::colorFormat");
        LENS_RETURN(debug, "VulkanWindowTarget::colorFormat", fromVk(swapchain_->format()));
    }

    // Everything that depends on the window size or has one entry per swapchain image.
    void VulkanWindowTarget::createSwapchainResources()
    {
        LENS_LOG_BEGIN(debug, "VulkanWindowTarget::createSwapchainResources");
        imageViews_ = std::make_unique<SwapchainImageViews>(device_, *swapchain_);

        depthImages_.clear();
        multisampledColor_.clear();
        const auto sampleFlag = static_cast<VkSampleCountFlagBits>(samples_); // the flag values are the counts
        for (uint32_t i = 0; i < framesInFlight_; ++i) {
            depthImages_.push_back(std::make_unique<Image>(allocator_, device_, ImageInfo{
                swapchain_->extent(), device_.depthFormat(), VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                VK_IMAGE_ASPECT_DEPTH_BIT, 1, sampleFlag}));
            if (samples_ > 1) {
                // The swapchain images have one sample; with anti-aliasing the scene is drawn into this and averaged into them.
                multisampledColor_.push_back(std::make_unique<Image>(allocator_, device_, ImageInfo{
                    swapchain_->extent(), swapchain_->format(), VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT, 1, sampleFlag}));
            }
        }

        sync_ = std::make_unique<Synchronization>(device_, swapchain_->imageCount(), framesInFlight_);
        LENS_LOG_END(debug, "VulkanWindowTarget::createSwapchainResources");
    }

    void VulkanWindowTarget::recreate(Rhi::Extent windowSize)
    {
        LENS_LOG_BEGIN(debug, "VulkanWindowTarget::recreate", windowSize);
        const auto begin = std::chrono::high_resolution_clock::now();

        device_.waitIdle();

        // Destroy what depends on the old images, then build the new swapchain from the old one.
        sync_.reset();
        depthImages_.clear();
        imageViews_.reset();
        auto fresh = std::make_unique<Swapchain>(surface_, device_, windowSize, vsync_, swapchain_->handle());
        swapchain_ = std::move(fresh); // the old swapchain is destroyed here
        createSwapchainResources();
        lastWindowSize_ = windowSize;
        vsyncChanged_ = false;
        samplesChanged_ = false;

        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::high_resolution_clock::now() - begin);
        std::cout << "Swapchain recreated - time taken: " << elapsed.count() << " milliseconds\n";
        LENS_LOG_END(debug, "VulkanWindowTarget::recreate");
    }

    Rhi::CommandList* VulkanWindowTarget::beginFrame()
    {
        LENS_LOG_BEGIN(trace, "VulkanWindowTarget::beginFrame");
        // A minimized window has size 0x0: nothing to draw until it is visible again.
        const Rhi::Extent windowSize = window_.framebufferSize();
        if (windowSize.width == 0 || windowSize.height == 0) {
            { LENS_LOG_END(trace, "VulkanWindowTarget::beginFrame", nullptr); return nullptr; }
        }
        if (windowSize != lastWindowSize_ || vsyncChanged_ || samplesChanged_) {
            recreate(windowSize);
        }

        const VkDevice device = device_.handle();

        // 1. Wait until the GPU finished the frame that last used this slot.
        const VkFence frameFence = sync_->inFlightFence(currentFrame_);
        LENS_VK_CHECK(vkWaitForFences(device, 1, &frameFence, VK_TRUE, UINT64_MAX));

        // 2. Ask the swapchain which image we may draw into.
        const VkResult acquired = vkAcquireNextImageKHR(
                device, swapchain_->handle(), UINT64_MAX, sync_->imageAvailable(currentFrame_), VK_NULL_HANDLE, &imageIndex_);
        if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
            recreate(windowSize); // nothing was submitted, so the caller just skips this frame
            { LENS_LOG_END(trace, "VulkanWindowTarget::beginFrame", nullptr); return nullptr; }
        }
        if (acquired != VK_SUBOPTIMAL_KHR) {
            check(acquired, "vkAcquireNextImageKHR");
        }

        // An image can be handed back while an older frame is still rendering into it.
        // Wait for whichever frame last used this image before reusing it.
        VkFence& imageFence = sync_->imageInFlight(imageIndex_);
        if (imageFence != VK_NULL_HANDLE) {
            LENS_VK_CHECK(vkWaitForFences(device, 1, &imageFence, VK_TRUE, UINT64_MAX));
        }
        imageFence = frameFence;
        LENS_VK_CHECK(vkResetFences(device, 1, &frameFence));

        // 3. Start recording and put both images into the layout needed for drawing.
        const VkCommandBuffer commandBuffer = commandBuffers_.begin(currentFrame_);
        gpuTimer_.beginFrame(commandBuffer, currentFrame_); // this slot's last frame has finished (its fence was waited for): read it back
        const Image& depth = *depthImages_[currentFrame_];

        // The swapchain image comes back in an unknown state. The source stage matches the stage the
        // image-available semaphore is waited at.
        transitionImage(commandBuffer, {
            swapchain_->images()[imageIndex_], VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_NONE,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT});
        // The depth image is cleared every frame, so its old contents do not matter.
        transitionImage(commandBuffer, {
            depth.handle(), VK_IMAGE_ASPECT_DEPTH_BIT,
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT});

        if (samples_ > 1) {
            const Image& multisampled = *multisampledColor_[currentFrame_];
            transitionImage(commandBuffer, {
                multisampled.handle(), VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT});
            // Draw into the multisampled image; the swapchain image receives the averaged result.
            commandList_.bind(commandBuffer, multisampled.view(), depth.view(), swapchain_->extent(), imageViews_->views()[imageIndex_]);
        } else {
            commandList_.bind(commandBuffer, imageViews_->views()[imageIndex_], depth.view(), swapchain_->extent());
        }
        frameOpen_ = true;
        LENS_RETURN(trace, "VulkanWindowTarget::beginFrame", &commandList_);
    }

    void VulkanWindowTarget::endFrame()
    {
        LENS_LOG_BEGIN(trace, "VulkanWindowTarget::endFrame");
        if (!frameOpen_) {
            LENS_RETURN_VOID(trace, "VulkanWindowTarget::endFrame");
        }
        frameOpen_ = false;

        const VkCommandBuffer commandBuffer = commandBuffers_.at(currentFrame_);

        // Hand the finished image to the presentation engine.
        transitionImage(commandBuffer, {
            swapchain_->images()[imageIndex_], VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE});
        commandBuffers_.end(currentFrame_);

        // Submit: wait for the image, draw, then signal that drawing is finished.
        const VkSemaphore waitSemaphores[] = {sync_->imageAvailable(currentFrame_)};
        const VkPipelineStageFlags waitStages[] = {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
        const VkSemaphore signalSemaphores[] = {sync_->renderFinished(imageIndex_)};

        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores = waitSemaphores;
        submitInfo.pWaitDstStageMask = waitStages;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &commandBuffer;
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = signalSemaphores;
        LENS_VK_CHECK(vkQueueSubmit(device_.graphicsQueue(), 1, &submitInfo, sync_->inFlightFence(currentFrame_)));

        // Present: show the image once drawing is finished.
        const VkSwapchainKHR swapchains[] = {swapchain_->handle()};
        VkPresentInfoKHR presentInfo{};
        presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores = signalSemaphores;
        presentInfo.swapchainCount = 1;
        presentInfo.pSwapchains = swapchains;
        presentInfo.pImageIndices = &imageIndex_;

        const VkResult presented = vkQueuePresentKHR(device_.presentQueue(), &presentInfo);
        if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR) {
            recreate(window_.framebufferSize());
        } else {
            check(presented, "vkQueuePresentKHR");
        }

        currentFrame_ = (currentFrame_ + 1) % framesInFlight_;
        LENS_LOG_END(trace, "VulkanWindowTarget::endFrame");
    }

} // Lens::Rhi::Vulkan

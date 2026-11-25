#include <lens/engine/Renderer.hpp>

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace Lens::Engine {

    using namespace Rhi::Vulkan;

    namespace {

        // A rectangle made of two triangles. Positions are in normalized device coordinates (-1..1 on both axes).
        std::vector<Vertex> rectangle()
        {
            return {
                {{-0.5f, -0.5f}, {1.0f, 0.0f, 0.0f}},
                {{0.5f, -0.5f}, {1.0f, 1.0f, 1.0f}},
                {{0.5f, 0.5f}, {0.0f, 1.0f, 0.0f}},
                {{-0.5f, -0.5f}, {1.0f, 0.0f, 0.0f}},
                {{0.5f, 0.5f}, {0.0f, 1.0f, 0.0f}},
                {{-0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}},
            };
        }

    } // namespace

    Renderer::Renderer() :
        vertexBuffer_(std::make_unique<VertexBuffer>(allocator_, device_, rectangle())),
        commandBuffers_(std::make_unique<CommandBuffers>(device_, framesInFlight_))
    {
        swapchain_ = std::make_unique<Swapchain>(window_, surface_, device_);
        renderPass_ = std::make_unique<RenderPass>(device_, swapchain_->format());
        pipeline_ = std::make_unique<GraphicsPipeline>(device_, *renderPass_);
        createSwapchainResources();
    }

    Renderer::~Renderer()
    {
        // The GPU may still be working on the last frames; wait before anything is destroyed.
        vkDeviceWaitIdle(device_.handle());
    }

    // Everything that has one entry per swapchain image.
    void Renderer::createSwapchainResources()
    {
        imageViews_ = std::make_unique<SwapchainImageViews>(device_, *swapchain_);
        framebuffers_ = std::make_unique<Framebuffers>(device_, *imageViews_, *renderPass_, swapchain_->extent());
        sync_ = std::make_unique<Synchronization>(device_, swapchain_->imageCount(), framesInFlight_);
    }

    void Renderer::drawFrame()
    {
        const VkDevice device = device_.handle();

        // 1. Wait until the GPU finished the frame that last used this slot.
        const VkFence frameFence = sync_->inFlightFence(currentFrame_);
        LENS_VK_CHECK(vkWaitForFences(device, 1, &frameFence, VK_TRUE, UINT64_MAX));

        // 2. Ask the swapchain which image we may draw into.
        uint32_t imageIndex = 0;
        const VkResult acquired = vkAcquireNextImageKHR(
                device, swapchain_->handle(), UINT64_MAX, sync_->imageAvailable(currentFrame_), VK_NULL_HANDLE, &imageIndex);
        if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
            recreateSwapchain(); // the window changed size; nothing was submitted, so just try again next frame
            return;
        }
        if (acquired != VK_SUBOPTIMAL_KHR) {
            check(acquired, "vkAcquireNextImageKHR");
        }

        // An image can be handed back while an older frame is still rendering into it.
        // Wait for whichever frame last used this image before reusing it.
        VkFence& imageFence = sync_->imageInFlight(imageIndex);
        if (imageFence != VK_NULL_HANDLE) {
            LENS_VK_CHECK(vkWaitForFences(device, 1, &imageFence, VK_TRUE, UINT64_MAX));
        }
        imageFence = frameFence;

        LENS_VK_CHECK(vkResetFences(device, 1, &frameFence));

        // 3. Record the drawing commands.
        commandBuffers_->record(
                currentFrame_,
                {renderPass_->handle(), framebuffers_->at(imageIndex), swapchain_->extent()},
                pipeline_->handle(),
                *vertexBuffer_);

        // 4. Submit: wait for the image, draw, then signal that drawing is finished.
        const VkSemaphore waitSemaphores[] = {sync_->imageAvailable(currentFrame_)};
        const VkPipelineStageFlags waitStages[] = {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
        const VkSemaphore signalSemaphores[] = {sync_->renderFinished(imageIndex)};
        const VkCommandBuffer commandBuffer = commandBuffers_->at(currentFrame_);

        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores = waitSemaphores;
        submitInfo.pWaitDstStageMask = waitStages;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &commandBuffer;
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = signalSemaphores;
        LENS_VK_CHECK(vkQueueSubmit(device_.graphicsQueue(), 1, &submitInfo, frameFence));

        // 5. Present: show the image once drawing is finished.
        const VkSwapchainKHR swapchains[] = {swapchain_->handle()};
        VkPresentInfoKHR presentInfo{};
        presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores = signalSemaphores;
        presentInfo.swapchainCount = 1;
        presentInfo.pSwapchains = swapchains;
        presentInfo.pImageIndices = &imageIndex;

        const VkResult presented = vkQueuePresentKHR(device_.presentQueue(), &presentInfo);
        if (presented == VK_ERROR_OUT_OF_DATE_KHR || presented == VK_SUBOPTIMAL_KHR || window_.isFramebufferResized()) {
            window_.setFramebufferResized(false);
            recreateSwapchain();
        } else {
            check(presented, "vkQueuePresentKHR");
        }

        currentFrame_ = (currentFrame_ + 1) % framesInFlight_;
    }

    void Renderer::start()
    {
        // Test hooks, used by scripts/ to exercise resizing and shutdown without a human:
        //   LENS_EXIT_AFTER_FRAMES=N   closes the window after N frames
        //   LENS_RESIZE_AT_FRAME=N     resizes the window at frame N and again at frame 2N
        const auto readEnv = [](const char* name) -> uint64_t {
            const char* value = std::getenv(name);
            return value != nullptr ? std::strtoull(value, nullptr, 10) : 0;
        };
        const uint64_t exitAfter = readEnv("LENS_EXIT_AFTER_FRAMES");
        const uint64_t resizeAt = readEnv("LENS_RESIZE_AT_FRAME");

        uint64_t frame = 0;
        window_.startLoop([&]() {
            drawFrame();
            ++frame;
            if (resizeAt != 0 && frame == resizeAt) window_.resize(900, 500);
            if (resizeAt != 0 && frame == 2 * resizeAt) window_.resize(1300, 700);
            if (exitAfter != 0 && frame >= exitAfter) window_.requestClose();
        }, true);
    }

    void Renderer::recreateSwapchain()
    {
        const auto begin = std::chrono::high_resolution_clock::now();

        // A minimized window has size 0x0: wait until it is visible again.
        auto [width, height] = window_.framebufferSize();
        while (width == 0 || height == 0) {
            glfwWaitEvents();
            std::tie(width, height) = window_.framebufferSize();
        }

        device_.waitIdle();

        // Destroy what depends on the old images, then build the new swapchain from the old one.
        sync_.reset();
        framebuffers_.reset();
        imageViews_.reset();
        auto fresh = std::make_unique<Swapchain>(window_, surface_, device_, swapchain_->handle());
        swapchain_ = std::move(fresh); // the old swapchain is destroyed here
        createSwapchainResources();

        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::high_resolution_clock::now() - begin);
        std::cout << "Swapchain recreated - time taken: " << elapsed.count() << " milliseconds\n";
    }

} // Lens::Engine

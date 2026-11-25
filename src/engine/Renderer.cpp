#include <lens/engine/Renderer.hpp>

#include <chrono>
#include <cstdlib>
#include <glm/gtc/matrix_transform.hpp>
#include <iostream>
#include <lens/rhi/vulkan/Barriers.hpp>

namespace Lens::Engine {

    using namespace Rhi::Vulkan;

    Renderer::Renderer()
    {
        cube_ = std::make_unique<Mesh>(allocator_, device_, makeCube());
        texture_ = std::make_unique<Texture>(allocator_, device_, makeCheckerboard());

        // Set 0 holds what is the same for the whole frame, set 1 what belongs to the object's material.
        const VkDescriptorSetLayoutBinding frameBinding{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
                                                        VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        const VkDescriptorSetLayoutBinding materialBinding{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
                                                           VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        frameLayout_ = std::make_unique<DescriptorSetLayout>(device_, std::span(&frameBinding, 1));
        materialLayout_ = std::make_unique<DescriptorSetLayout>(device_, std::span(&materialBinding, 1));

        const std::array<VkDescriptorPoolSize, 2> poolSizes{{
            {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 8},
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 8},
        }};
        descriptorPool_ = std::make_unique<DescriptorPool>(device_, 16, poolSizes);

        for (FrameResources& frame : frames_) {
            frame.uniforms = std::make_unique<Buffer>(allocator_, sizeof(FrameUniforms),
                                                      VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, BufferMemory::HostWritable);
            frame.descriptorSet = descriptorPool_->allocate(*frameLayout_);
            writeUniformBuffer(device_, frame.descriptorSet, 0, *frame.uniforms);
        }
        materialSet_ = descriptorPool_->allocate(*materialLayout_);
        writeTexture(device_, materialSet_, 0, *texture_);

        commandBuffers_ = std::make_unique<CommandBuffers>(device_, framesInFlight_);

        swapchain_ = std::make_unique<Swapchain>(window_, surface_, device_);
        pipeline_ = std::make_unique<MeshPipeline>(device_, MeshPipelineInfo{
            swapchain_->format(), device_.depthFormat(), frameLayout_->handle(), materialLayout_->handle()});
        createSwapchainResources();
    }

    Renderer::~Renderer()
    {
        // The GPU may still be working on the last frames; wait before anything is destroyed.
        vkDeviceWaitIdle(device_.handle());
    }

    // Everything that depends on the window size or has one entry per swapchain image.
    void Renderer::createSwapchainResources()
    {
        imageViews_ = std::make_unique<SwapchainImageViews>(device_, *swapchain_);

        depthImages_.clear();
        for (uint32_t i = 0; i < framesInFlight_; ++i) {
            depthImages_.push_back(std::make_unique<Image>(allocator_, device_, ImageInfo{
                swapchain_->extent(), device_.depthFormat(), VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                VK_IMAGE_ASPECT_DEPTH_BIT}));
        }

        sync_ = std::make_unique<Synchronization>(device_, swapchain_->imageCount(), framesInFlight_);
    }

    // Test hook: LENS_FIXED_TIME=<seconds> freezes the animation so captured frames are reproducible.
    double Renderer::sceneTime() const
    {
        if (const char* fixed = std::getenv("LENS_FIXED_TIME")) {
            return std::strtod(fixed, nullptr);
        }
        return Platform::Window::time();
    }

    void Renderer::updateUniforms()
    {
        const VkExtent2D extent = swapchain_->extent();
        const float aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);

        FrameUniforms uniforms{};
        uniforms.view = camera_.view();
        uniforms.projection = camera_.projection(aspect);
        uniforms.lightDirection = glm::vec4(glm::normalize(glm::vec3(-0.5f, -1.0f, -0.3f)), 0.0f);
        frames_[currentFrame_].uniforms->write(&uniforms, sizeof(uniforms));
    }

    void Renderer::recordFrame(VkCommandBuffer commandBuffer, uint32_t imageIndex)
    {
        const VkImage swapchainImage = swapchain_->images()[imageIndex];
        const Image& depth = *depthImages_[currentFrame_];
        const VkExtent2D extent = swapchain_->extent();

        // The swapchain image comes back in an unknown state: make it writable as a colour attachment.
        // The source stage matches the stage the image-available semaphore is waited at.
        transitionImage(commandBuffer, {
            swapchainImage, VK_IMAGE_ASPECT_COLOR_BIT,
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

        VkRenderingAttachmentInfo colorAttachment{};
        colorAttachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        colorAttachment.imageView = imageViews_->views()[imageIndex];
        colorAttachment.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAttachment.clearValue.color = {{0.02f, 0.02f, 0.05f, 1.0f}};

        VkRenderingAttachmentInfo depthAttachment{};
        depthAttachment.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        depthAttachment.imageView = depth.view();
        depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
        depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depthAttachment.clearValue.depthStencil = {1.0f, 0}; // 1.0 is the far plane

        VkRenderingInfo renderingInfo{};
        renderingInfo.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        renderingInfo.renderArea.extent = extent;
        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = 1;
        renderingInfo.pColorAttachments = &colorAttachment;
        renderingInfo.pDepthAttachment = &depthAttachment;
        vkCmdBeginRendering(commandBuffer, &renderingInfo);

        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_->handle());

        VkViewport viewport{};
        viewport.width = static_cast<float>(extent.width);
        viewport.height = static_cast<float>(extent.height);
        viewport.maxDepth = 1.0f;
        vkCmdSetViewport(commandBuffer, 0, 1, &viewport);
        VkRect2D scissor{};
        scissor.extent = extent;
        vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

        const VkDescriptorSet sets[] = {frames_[currentFrame_].descriptorSet, materialSet_};
        vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_->layout(), 0, 2, sets, 0, nullptr);

        // The scene: a spinning cube, a small cube circling it, and a flat slab as the floor.
        const auto t = static_cast<float>(sceneTime());
        const glm::mat4 identity(1.0f);
        const glm::mat4 spinning = glm::rotate(identity, t * 0.9f, glm::normalize(glm::vec3(0.3f, 1.0f, 0.2f)));
        const glm::vec3 orbit(2.2f * std::cos(t), 0.4f * std::sin(2.0f * t), 2.2f * std::sin(t));
        const glm::mat4 circling = glm::translate(identity, orbit) *
                                   glm::rotate(identity, -2.0f * t, glm::vec3(0.0f, 1.0f, 0.0f)) *
                                   glm::scale(identity, glm::vec3(0.4f));
        const glm::mat4 floor = glm::translate(identity, glm::vec3(0.0f, -1.3f, 0.0f)) *
                                glm::scale(identity, glm::vec3(7.0f, 0.1f, 7.0f));

        for (const glm::mat4& model : {spinning, circling, floor}) {
            const MeshPushConstants push{model};
            vkCmdPushConstants(commandBuffer, pipeline_->layout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(push), &push);
            cube_->draw(commandBuffer);
        }

        vkCmdEndRendering(commandBuffer);

        // Hand the finished image to the presentation engine.
        transitionImage(commandBuffer, {
            swapchainImage, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE});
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

        // 3. Update the uniforms and record the drawing commands.
        updateUniforms();
        const VkCommandBuffer commandBuffer = commandBuffers_->begin(currentFrame_);
        recordFrame(commandBuffer, imageIndex);
        commandBuffers_->end(currentFrame_);

        // 4. Submit: wait for the image, draw, then signal that drawing is finished.
        const VkSemaphore waitSemaphores[] = {sync_->imageAvailable(currentFrame_)};
        const VkPipelineStageFlags waitStages[] = {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
        const VkSemaphore signalSemaphores[] = {sync_->renderFinished(imageIndex)};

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
        depthImages_.clear();
        imageViews_.reset();
        auto fresh = std::make_unique<Swapchain>(window_, surface_, device_, swapchain_->handle());
        swapchain_ = std::move(fresh); // the old swapchain is destroyed here
        createSwapchainResources();

        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::high_resolution_clock::now() - begin);
        std::cout << "Swapchain recreated - time taken: " << elapsed.count() << " milliseconds\n";
    }

} // Lens::Engine

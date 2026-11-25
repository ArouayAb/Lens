#include <lens/rhi/vulkan/CommandBuffers.hpp>

namespace Lens::Rhi::Vulkan {

    CommandBuffers::CommandBuffers(const Device& device, uint32_t count) : device_(device.handle())
    {
        VkCommandPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.queueFamilyIndex = device.queueFamilies().graphics;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; // each buffer is re-recorded every frame
        LENS_VK_CHECK(vkCreateCommandPool(device_, &poolInfo, nullptr, &pool_));

        commandBuffers_.resize(count);
        VkCommandBufferAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = pool_;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = count;
        const VkResult result = vkAllocateCommandBuffers(device_, &allocInfo, commandBuffers_.data());
        if (result != VK_SUCCESS) {
            vkDestroyCommandPool(device_, pool_, nullptr);
            check(result, "vkAllocateCommandBuffers");
        }
    }

    CommandBuffers::~CommandBuffers()
    {
        vkDestroyCommandPool(device_, pool_, nullptr); // also frees the command buffers allocated from it
    }

    void CommandBuffers::record(uint32_t frame, const FrameTarget& target, VkPipeline pipeline, const VertexBuffer& vertexBuffer) const
    {
        const VkCommandBuffer commandBuffer = commandBuffers_.at(frame);
        LENS_VK_CHECK(vkResetCommandBuffer(commandBuffer, 0));

        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        LENS_VK_CHECK(vkBeginCommandBuffer(commandBuffer, &beginInfo));

        const VkClearValue clearColor{{{0.0f, 0.0f, 0.0f, 1.0f}}};
        VkRenderPassBeginInfo passInfo{};
        passInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        passInfo.renderPass = target.renderPass;
        passInfo.framebuffer = target.framebuffer;
        passInfo.renderArea.extent = target.extent;
        passInfo.clearValueCount = 1;
        passInfo.pClearValues = &clearColor;
        vkCmdBeginRenderPass(commandBuffer, &passInfo, VK_SUBPASS_CONTENTS_INLINE);

        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);

        VkViewport viewport{};
        viewport.width = static_cast<float>(target.extent.width);
        viewport.height = static_cast<float>(target.extent.height);
        viewport.maxDepth = 1.0f;
        vkCmdSetViewport(commandBuffer, 0, 1, &viewport);

        VkRect2D scissor{};
        scissor.extent = target.extent;
        vkCmdSetScissor(commandBuffer, 0, 1, &scissor);

        const VkBuffer vertexBuffers[] = {vertexBuffer.handle()};
        const VkDeviceSize offsets[] = {0};
        vkCmdBindVertexBuffers(commandBuffer, 0, 1, vertexBuffers, offsets);
        vkCmdDraw(commandBuffer, vertexBuffer.vertexCount(), 1, 0, 0);

        vkCmdEndRenderPass(commandBuffer);
        LENS_VK_CHECK(vkEndCommandBuffer(commandBuffer));
    }

} // Lens::Rhi::Vulkan

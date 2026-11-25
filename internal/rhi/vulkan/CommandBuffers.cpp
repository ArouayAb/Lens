#include "rhi/vulkan/CommandBuffers.hpp"
#include "util/Log.hpp"

namespace Lens::Rhi::Vulkan {

    CommandBuffers::CommandBuffers(const Device& device, uint32_t count) : device_(device.handle())
    {
        LENS_LOG_BEGIN(trace, "CommandBuffers::CommandBuffers", device, count);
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
        LENS_LOG_END(trace, "CommandBuffers::CommandBuffers");
    }

    CommandBuffers::~CommandBuffers()
    {
        LENS_LOG_BEGIN(trace, "CommandBuffers::~CommandBuffers");
        vkDestroyCommandPool(device_, pool_, nullptr); // also frees the command buffers allocated from it
        LENS_LOG_END(trace, "CommandBuffers::~CommandBuffers");
    }

    VkCommandBuffer CommandBuffers::begin(uint32_t frame) const
    {
        LENS_LOG_BEGIN(trace, "CommandBuffers::begin", frame);
        const VkCommandBuffer commandBuffer = commandBuffers_.at(frame);
        LENS_VK_CHECK(vkResetCommandBuffer(commandBuffer, 0));

        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        LENS_VK_CHECK(vkBeginCommandBuffer(commandBuffer, &beginInfo));
        { LENS_LOG_END(trace, "CommandBuffers::begin", commandBuffer); return commandBuffer; }
    }

    void CommandBuffers::end(uint32_t frame) const
    {
        LENS_LOG_BEGIN(trace, "CommandBuffers::end", frame);
        LENS_VK_CHECK(vkEndCommandBuffer(commandBuffers_.at(frame)));
        LENS_LOG_END(trace, "CommandBuffers::end");
    }

} // Lens::Rhi::Vulkan

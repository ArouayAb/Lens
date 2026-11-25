#pragma once

#include <vulkan/vulkan_core.h>
#include "util/Log.hpp"
#include <lens/core/Immovable.hpp>
#include "rhi/vulkan/Device.hpp"
#include <vector>

namespace Lens::Rhi::Vulkan {

    // One command buffer per frame in flight. A command buffer holds the list of GPU commands for a frame.
    class CommandBuffers : Immovable {
    public:
        CommandBuffers(const Device& device, uint32_t count);
        ~CommandBuffers();

        // Clears the buffer's previous contents and starts recording. Call end() when done.
        [[nodiscard]] VkCommandBuffer begin(uint32_t frame) const;
        void end(uint32_t frame) const;

        [[nodiscard]] VkCommandBuffer at(uint32_t frame) const { return commandBuffers_.at(frame); }

    private:
        VkDevice device_;
        VkCommandPool pool_{VK_NULL_HANDLE};
        std::vector<VkCommandBuffer> commandBuffers_;
    };

} // Lens::Rhi::Vulkan

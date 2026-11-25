#pragma once

#include <vulkan/vulkan_core.h>
#include "Device.hpp"
#include "RenderPass.hpp"
#include "VkUtils.hpp"

namespace Lens {

    // All the fixed settings and shaders that turn vertices into pixels.
    class GraphicsPipeline : Immovable {
    public:
        GraphicsPipeline(const Device& device, const RenderPass& renderPass);
        ~GraphicsPipeline();

        [[nodiscard]] VkPipeline handle() const noexcept { return pipeline_; }

    private:
        VkDevice device_;
        VkPipelineLayout layout_{VK_NULL_HANDLE};
        VkPipeline pipeline_{VK_NULL_HANDLE};
    };

} // Lens

#pragma once

#include <vulkan/vulkan_core.h>
#include <lens/rhi/vulkan/Device.hpp>
#include <lens/rhi/vulkan/VkUtils.hpp>

namespace Lens::Rhi::Vulkan {

    // Describes what a drawing pass does with its images: clear on start, keep the result, end ready to present.
    class RenderPass : Immovable {
    public:
        RenderPass(const Device& device, VkFormat colorFormat);
        ~RenderPass();

        [[nodiscard]] VkRenderPass handle() const noexcept { return renderPass_; }

    private:
        VkDevice device_;
        VkRenderPass renderPass_{VK_NULL_HANDLE};
    };

} // Lens::Rhi::Vulkan

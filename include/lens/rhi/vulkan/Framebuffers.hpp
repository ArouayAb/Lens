#pragma once

#include <vulkan/vulkan_core.h>
#include <vector>
#include <lens/rhi/vulkan/Device.hpp>
#include <lens/rhi/vulkan/RenderPass.hpp>
#include <lens/rhi/vulkan/SwapchainImageViews.hpp>
#include <lens/rhi/vulkan/VkUtils.hpp>

namespace Lens::Rhi::Vulkan {

    // Connects each swapchain image view to the render pass, at the swapchain's size.
    class Framebuffers : Immovable {
    public:
        Framebuffers(const Device& device, const SwapchainImageViews& views, const RenderPass& renderPass, VkExtent2D extent);
        ~Framebuffers();

        [[nodiscard]] VkFramebuffer at(uint32_t imageIndex) const { return framebuffers_.at(imageIndex); }

    private:
        VkDevice device_;
        std::vector<VkFramebuffer> framebuffers_;
    };

} // Lens::Rhi::Vulkan

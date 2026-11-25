#pragma once

#include <vulkan/vulkan_core.h>
#include <vector>
#include "Device.hpp"
#include "RenderPass.hpp"
#include "SwapchainImageViews.hpp"
#include "VkUtils.hpp"

namespace Lens {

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

} // Lens

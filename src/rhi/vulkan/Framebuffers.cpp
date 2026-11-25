#include <lens/rhi/vulkan/Framebuffers.hpp>

namespace Lens::Rhi::Vulkan {

    Framebuffers::Framebuffers(const Device& device, const SwapchainImageViews& views, const RenderPass& renderPass, VkExtent2D extent) :
        device_(device.handle())
    {
        framebuffers_.reserve(views.views().size());
        for (VkImageView view : views.views()) {
            VkFramebufferCreateInfo createInfo{};
            createInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
            createInfo.renderPass = renderPass.handle();
            createInfo.attachmentCount = 1;
            createInfo.pAttachments = &view;
            createInfo.width = extent.width;
            createInfo.height = extent.height;
            createInfo.layers = 1;

            VkFramebuffer framebuffer = VK_NULL_HANDLE;
            LENS_VK_CHECK(vkCreateFramebuffer(device_, &createInfo, nullptr, &framebuffer));
            framebuffers_.push_back(framebuffer);
        }
    }

    Framebuffers::~Framebuffers()
    {
        for (VkFramebuffer framebuffer : framebuffers_) {
            vkDestroyFramebuffer(device_, framebuffer, nullptr);
        }
    }

} // Lens::Rhi::Vulkan

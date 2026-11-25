//
// Created by Arouay on 02/04/2023.
//

#pragma once

#include <vulkan/vulkan_core.h>
#include <vector>

namespace Lens {

    class Framebuffers {
    private:
        std::vector<VkFramebuffer> swapchainFramebuffers;
        VkDevice* device;
        std::vector<VkImageView>* swapChainImageViews;
        VkRenderPass* renderPass;
        VkExtent2D* swapchainExtent;

        void createFramebuffers();
    public:
        Framebuffers(VkDevice *device, std::vector<VkImageView>* swapChainImageViews, VkRenderPass* renderPass, VkExtent2D* swapchainExtent);
        ~Framebuffers();

        std::vector<VkFramebuffer>* getFramebuffers();
    };

} // Lens

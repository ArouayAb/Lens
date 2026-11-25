//
// Created by Arouay on 02/04/2023.
//

#pragma once

#include <vulkan/vulkan_core.h>

namespace Lens {

    class RenderPass {
    private:
        VkRenderPass renderPass{};
        VkDevice* device;
        VkFormat* swapchainImageFormat;

        void createRenderPass();
    public:
        RenderPass(VkDevice* device, VkFormat* swapchainImageFormat);
        ~RenderPass();

        VkRenderPass* getRenderPass();
    };

} // Lens

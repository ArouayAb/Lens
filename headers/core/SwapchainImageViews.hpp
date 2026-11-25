//
// Created by Arouay on 02/04/2023.
//

#pragma once

#include <vulkan/vulkan_core.h>
#include <vector>

namespace Lens {

    class SwapchainImageViews {
    private:
        std::vector<VkImageView> swapChainImageViews;
        VkDevice* device;
        std::vector<VkImage>* swapChainImages;
        VkFormat* swapChainImageFormat;

        void createImageViews();
    public:
        SwapchainImageViews(VkDevice* device, std::vector<VkImage>* swapChainImages, VkFormat* swapChainImageFormat);
        ~SwapchainImageViews();

        std::vector<VkImageView>* getSwapchainImageViews();
    };

} // Lens

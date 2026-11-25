//
// Created by Arouay on 02/04/2023.
//

#pragma once

#include <vulkan/vulkan_core.h>
#include <vector>
#include "Vertex.hpp"

namespace Lens {

    class CommandBuffers {
    private:
        VkCommandPool commandPool{};
        std::vector<VkCommandBuffer> commandBuffers;
        VkPhysicalDevice* physicalDevice;
        VkDevice* device;
        VkSurfaceKHR* surface;
        std::vector<VkFramebuffer>* swapchainFramebuffers;
        VkRenderPass* renderPass;
        VkExtent2D* swapChainExtent;
        VkPipeline* graphicsPipeline;
        VkBuffer* vertexBuffer;
        std::vector<Vertex>* vertices;

        void createCommandBuffers();
        void createCommandPool();
    public:
        CommandBuffers(
                VkPhysicalDevice* physicalDevice,
                VkDevice* device,
                VkSurfaceKHR* surface,
                std::vector<VkFramebuffer>* swapchainFramebuffers,
                VkRenderPass* renderPass,
                VkExtent2D* swapChainExtent,
                VkPipeline* graphicsPipeline,
                VkBuffer* vertexBuffer,
                std::vector<Vertex>* vertices
                );

        ~CommandBuffers();
        std::vector<VkCommandBuffer>* getCommandBuffer();

        void recordCommandBuffer(uint32_t currentFrame, uint32_t imageIndex);
    };

} // Lens

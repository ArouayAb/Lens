//
// Created by Arouay on 02/04/2023.
//

#include <vulkan/vulkan_core.h>
#include <stdexcept>
#include "Synchronization.hpp"

namespace Lens {
    Synchronization::Synchronization(VkDevice* device, std::vector<VkImage>* swapchainImages, VkQueue* graphicsQueue, const uint32_t MAX_FRAMES_IN_FLIGHT) :
        MAX_FRAMES_IN_FLIGHT(MAX_FRAMES_IN_FLIGHT),
        device(device),
        swapchainImages(swapchainImages),
        graphicsQueue(graphicsQueue)
    {
        createSyncObjects();
    }

    Synchronization::~Synchronization() {
        vkQueueWaitIdle(*graphicsQueue);
        for(auto semaphore : renderFinishedSemaphores)
        {
            vkDestroySemaphore(*device, semaphore, nullptr);
        }
        for(uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++)
        {
            vkDestroySemaphore(*device, imageAvailableSemaphores[i], nullptr);
            vkDestroyFence(*device, inFlightFences[i], nullptr);
        }
    }

    void Synchronization::createSyncObjects()
    {
        imageAvailableSemaphores.resize(MAX_FRAMES_IN_FLIGHT);
        // One per swapchain image: the presentation engine holds this semaphore until the image is re-acquired.
        renderFinishedSemaphores.resize(swapchainImages->size());
        inFlightFences.resize(MAX_FRAMES_IN_FLIGHT);
        imagesInFlight.resize(swapchainImages->size(), VK_NULL_HANDLE);

        VkSemaphoreCreateInfo semaphoreInfos{};
        semaphoreInfos.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

        VkFenceCreateInfo fenceInfos{};
        fenceInfos.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfos.flags = VK_FENCE_CREATE_SIGNALED_BIT;

        for(uint32_t i = 0; i < MAX_FRAMES_IN_FLIGHT; i++)
        {
            if (vkCreateSemaphore(*device, &semaphoreInfos, nullptr, &imageAvailableSemaphores[i]) != VK_SUCCESS ||
                vkCreateFence(*device, &fenceInfos, nullptr, &inFlightFences[i]) != VK_SUCCESS){
                throw std::runtime_error("Failed to create syncronization objects for a frame!");
            }
        }

        for(auto& semaphore : renderFinishedSemaphores)
        {
            if (vkCreateSemaphore(*device, &semaphoreInfos, nullptr, &semaphore) != VK_SUCCESS)
            {
                throw std::runtime_error("Failed to create a render finished semaphore!");
            }
        }
    }

    std::vector<VkSemaphore>* Synchronization::getImageAvailableSemaphores() {
        return &imageAvailableSemaphores;
    }

    std::vector<VkSemaphore>* Synchronization::getRenderFinishedSemaphores() {
        return &renderFinishedSemaphores;
    }

    std::vector<VkFence>* Synchronization::getInFlightFences() {
        return &inFlightFences;
    }

    std::vector<VkFence>* Synchronization::getImagesInFlight() {
        return &imagesInFlight;
    }
} // Lens
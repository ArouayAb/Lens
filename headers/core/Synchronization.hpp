//
// Created by Arouay on 02/04/2023.
//

#pragma once

#include <vector>
#include <vulkan/vulkan_core.h>

namespace Lens {

    class Synchronization {
    private:
        const uint32_t MAX_FRAMES_IN_FLIGHT;
        std::vector<VkSemaphore> imageAvailableSemaphores;
        std::vector<VkSemaphore> renderFinishedSemaphores;
        std::vector<VkFence> inFlightFences;
        std::vector<VkFence> imagesInFlight;
        VkDevice* device;
        std::vector<VkImage>* swapchainImages;
        VkQueue* graphicsQueue;

        void createSyncObjects();
    public:
        Synchronization(VkDevice* device, std::vector<VkImage>* swapchainImages, VkQueue* graphicsQueue, uint32_t MAX_FRAMES_IN_FLIGHT);
        ~Synchronization();

        std::vector<VkSemaphore>* getImageAvailableSemaphores();
        std::vector<VkSemaphore>* getRenderFinishedSemaphores();
        std::vector<VkFence>* getInFlightFences();
        std::vector<VkFence>* getImagesInFlight();
    };

} // Lens

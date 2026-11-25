//
// Created by Arouay on 31/03/2023.
//

#pragma once

#include <vulkan/vulkan_core.h>
#include <vector>
#include <stdexcept>
#include "Debug.hpp"
#include "QueueFamilyIndices.hpp"
#include "SwapchainSupportDetails.hpp"
#include "ExtentionsUtils.hpp"
#include "Constants.hpp"

namespace Lens {

    class Device {
    private:
        VkInstance* instance;
        VkSurfaceKHR* surface;
        VkPhysicalDevice physicalDevice{};
        VkDevice device{};
        VkQueue graphicsQueue{};
        VkQueue presentationQueue{};

        bool isDeviceSuitable(VkPhysicalDevice candidate);
        void pickPhysicalDevice();
        void createLogicalDevice();
    public:
        explicit Device(VkInstance* instance, VkSurfaceKHR* surface);
        ~Device();

        VkPhysicalDevice* getPhysicalDevice();
        VkDevice* getDevice();
        VkQueue* getGraphicsQueue();
        VkQueue* getPresentationQueue();
    };

} // Lens

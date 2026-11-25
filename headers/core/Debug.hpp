//
// Created by Arouay on 30/03/2023.
//

#pragma once

#include <vector>
#include <vulkan/vulkan_core.h>
#include <cstring>

namespace Lens {

    class Debug {
    private:
        VkDebugUtilsMessengerCreateInfoEXT createInfo{};
        static std::vector<const char*> validationLayers;
        VkDebugUtilsMessengerEXT debugMessenger{};
        VkInstance* instance;

        static VkBool32 VKAPI_CALL debugCallback(
                VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
                VkDebugUtilsMessageTypeFlagsEXT messageType,
                const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
                void* pUserData
                );
        VkResult createDebugUtilsMessengerEXT(VkInstance* instanceHandle);
        void destroyDebugUtilsMessengerEXT(VkInstance* instanceHandle);
    public:
        explicit Debug(VkInstance* instance);
        ~Debug();

        static bool checkValidationLayerSupport();
        void setupDebugMessenger();
        static void fillDebugUtilsMessengerCreateInfo(VkDebugUtilsMessengerCreateInfoEXT& createInfo);
        static const std::vector<const char *> &getValidationLayers();
    };

} // Lens

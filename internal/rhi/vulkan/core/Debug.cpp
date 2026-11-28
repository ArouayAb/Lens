#include "rhi/vulkan/core/Debug.hpp"
#include "util/diagnostics/Log.hpp"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include "rhi/vulkan/core/Constants.hpp"

namespace Lens::Rhi::Vulkan {

    const std::vector<const char*>& Debug::validationLayers()
    {
        static const std::vector<const char*> layers{ "VK_LAYER_KHRONOS_validation" };
        return layers;
    }

    bool Debug::checkValidationLayerSupport()
    {
        uint32_t count = 0;
        vkEnumerateInstanceLayerProperties(&count, nullptr);
        std::vector<VkLayerProperties> available(count);
        vkEnumerateInstanceLayerProperties(&count, available.data());

        return std::all_of(validationLayers().begin(), validationLayers().end(), [&](const char* wanted) {
            return std::any_of(available.begin(), available.end(), [wanted](const VkLayerProperties& layer) {
                return std::strcmp(wanted, layer.layerName) == 0;
            });
        });
    }

    VkBool32 VKAPI_CALL Debug::callback(
            VkDebugUtilsMessageSeverityFlagBitsEXT severity,
            VkDebugUtilsMessageTypeFlagsEXT /*type*/,
            const VkDebugUtilsMessengerCallbackDataEXT* data,
            void* /*userData*/)
    {
        if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
            std::cerr << "\nValidation Layer: " << data->pMessage << '\n';
            if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) LENS_LOG(error, "Validation: {}", data->pMessage);
            else LENS_LOG(warn, "Validation: {}", data->pMessage);
        }
        return VK_FALSE; // never abort the call that triggered the message
    }

    void Debug::fillMessengerCreateInfo(VkDebugUtilsMessengerCreateInfoEXT& createInfo)
    {
        createInfo = {};
        createInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
        createInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT |
                                     VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                                     VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        createInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                                 VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                                 VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        createInfo.pfnUserCallback = callback;
    }

    Debug::Debug(const Instance& instance) : instance_(instance.handle())
    {
        if (!constants::enable_Validation_Layers) {
            return; // nothing to set up in Release
        }

        // The messenger functions belong to an extension, so they must be looked up by name.
        auto create = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
                vkGetInstanceProcAddr(instance_, "vkCreateDebugUtilsMessengerEXT"));
        if (create == nullptr) {
            throw std::runtime_error("vkCreateDebugUtilsMessengerEXT is not available");
        }

        VkDebugUtilsMessengerCreateInfoEXT createInfo{};
        fillMessengerCreateInfo(createInfo);
        LENS_VK_CHECK(create(instance_, &createInfo, nullptr, &messenger_));
    }

    Debug::~Debug()
    {
        if (messenger_ == VK_NULL_HANDLE) {
            return;
        }
        auto destroy = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
                vkGetInstanceProcAddr(instance_, "vkDestroyDebugUtilsMessengerEXT"));
        if (destroy != nullptr) {
            destroy(instance_, messenger_, nullptr);
        }
    }

} // Lens::Rhi::Vulkan

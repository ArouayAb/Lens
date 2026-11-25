//
// Created by Arouay on 30/03/2023.
//

#include <memory>
#include "Instance.hpp"
#include "Constants.hpp"
#include "ExtentionsUtils.hpp"

namespace dvk {
    Instance::Instance() {
        init();
    }

    Instance::~Instance() {
        vkDestroyInstance(instance, nullptr);
    }

    void Instance::init() {

        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "First Triangle!";
        // Khronos's version macros contain C-style casts that we cannot change.
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-cast"
#endif
        appInfo.applicationVersion = VK_MAKE_API_VERSION(0, 1, 0, 0);
        appInfo.pEngineName = "No Engine";
        appInfo.engineVersion = VK_MAKE_API_VERSION(0, 1, 0, 0);
        appInfo.apiVersion = VK_API_VERSION_1_3;
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

        VkInstanceCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        createInfo.pApplicationInfo = &appInfo;
#ifdef __APPLE__
        // Tell the loader to also list portability drivers such as MoltenVK when enumerating GPUs.
        createInfo.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
#endif

        std::vector<const char*> glfwExtensions = utils::getRequiredExtensions();
        createInfo.enabledExtensionCount = static_cast<uint32_t>(glfwExtensions.size());
        createInfo.ppEnabledExtensionNames = glfwExtensions.data();

        VkDebugUtilsMessengerCreateInfoEXT debugCreateInfo{};
        if (constants::enable_Validation_Layers)
        {
            createInfo.enabledLayerCount = static_cast<uint32_t>(Debug::getValidationLayers().size());
            createInfo.ppEnabledLayerNames = Debug::getValidationLayers().data();

            Debug::fillDebugUtilsMessengerCreateInfo(debugCreateInfo);
            createInfo.pNext = &debugCreateInfo;
        }
        else
        {
            createInfo.enabledLayerCount = 0;

            createInfo.pNext = nullptr;
        }

        uint32_t extensionCount = 0;
        vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, nullptr);

        std::vector<VkExtensionProperties> extensions(extensionCount);
        vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, extensions.data());

        if (constants::enable_Validation_Layers && !Debug::checkValidationLayerSupport())
        {
            throw std::runtime_error("Validation layers requested but not available.");
        }
        utils::checkExtensionsCompatibility(glfwExtensions, extensions);

        if (vkCreateInstance(&createInfo, nullptr, &instance) != VK_SUCCESS)
        {
            throw std::runtime_error("Failed to create an instance!");
        }
    }

    VkInstance* Instance::getInstance() {
        return &instance;
    }
} // dvk
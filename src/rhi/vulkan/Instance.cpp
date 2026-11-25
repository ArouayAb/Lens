#include <lens/rhi/vulkan/Instance.hpp>

#include <stdexcept>
#include <lens/rhi/vulkan/Constants.hpp>
#include <lens/rhi/vulkan/Debug.hpp>
#include <lens/rhi/vulkan/Extensions.hpp>

namespace Lens::Rhi::Vulkan {

    Instance::Instance(bool withSurface)
    {
        VkApplicationInfo appInfo{};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "Lens";
        appInfo.pEngineName = "Lens";
        // Khronos's version macros contain C-style casts that we cannot change.
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wold-style-cast"
#endif
        appInfo.applicationVersion = VK_MAKE_API_VERSION(0, 1, 0, 0);
        appInfo.engineVersion = VK_MAKE_API_VERSION(0, 1, 0, 0);
        appInfo.apiVersion = VK_API_VERSION_1_3;
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

        const std::vector<const char*> extensions = utils::getRequiredInstanceExtensions(withSurface);
        utils::checkInstanceExtensions(extensions);

        VkInstanceCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        createInfo.pApplicationInfo = &appInfo;
        createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
        createInfo.ppEnabledExtensionNames = extensions.data();
#ifdef __APPLE__
        // Tell the loader to also list portability drivers such as MoltenVK when enumerating GPUs.
        createInfo.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
#endif

        // Chaining a messenger here lets validation report problems in vkCreateInstance itself.
        VkDebugUtilsMessengerCreateInfoEXT debugCreateInfo{};
        if (constants::enable_Validation_Layers) {
            if (!Debug::checkValidationLayerSupport()) {
                throw std::runtime_error("Validation layers requested but not available.");
            }
            const auto& layers = Debug::validationLayers();
            createInfo.enabledLayerCount = static_cast<uint32_t>(layers.size());
            createInfo.ppEnabledLayerNames = layers.data();
            Debug::fillMessengerCreateInfo(debugCreateInfo);
            createInfo.pNext = &debugCreateInfo;
        }

        LENS_VK_CHECK(vkCreateInstance(&createInfo, nullptr, &instance_));
    }

    Instance::~Instance()
    {
        vkDestroyInstance(instance_, nullptr);
    }

} // Lens::Rhi::Vulkan

// This is the one translation unit that contains VMA's implementation.
#define VMA_STATIC_VULKAN_FUNCTIONS 1
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 0
#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.h>

#include "rhi/vulkan/memory/Allocator.hpp"

namespace Lens::Rhi::Vulkan {

    Allocator::Allocator(const Instance& instance, const Device& device)
    {
        VmaAllocatorCreateInfo createInfo{};
        createInfo.vulkanApiVersion = VK_API_VERSION_1_3;
        createInfo.instance = instance.handle();
        createInfo.physicalDevice = device.physical();
        createInfo.device = device.handle();
        LENS_VK_CHECK(vmaCreateAllocator(&createInfo, &allocator_));
    }

    Allocator::~Allocator()
    {
        vmaDestroyAllocator(allocator_);
    }

} // Lens::Rhi::Vulkan

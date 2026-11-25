// This is the one translation unit that contains VMA's implementation.
#define VMA_STATIC_VULKAN_FUNCTIONS 1
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 0
#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.h>
#include "util/Log.hpp"

#include "rhi/vulkan/Allocator.hpp"

namespace Lens::Rhi::Vulkan {

    Allocator::Allocator(const Instance& instance, const Device& device)
    {
        LENS_LOG_BEGIN(info, "Allocator::Allocator", instance, device);
        VmaAllocatorCreateInfo createInfo{};
        createInfo.vulkanApiVersion = VK_API_VERSION_1_3;
        createInfo.instance = instance.handle();
        createInfo.physicalDevice = device.physical();
        createInfo.device = device.handle();
        LENS_VK_CHECK(vmaCreateAllocator(&createInfo, &allocator_));
        LENS_LOG_END(info, "Allocator::Allocator");
    }

    Allocator::~Allocator()
    {
        LENS_LOG_BEGIN(info, "Allocator::~Allocator");
        vmaDestroyAllocator(allocator_);
        LENS_LOG_END(info, "Allocator::~Allocator");
    }

} // Lens::Rhi::Vulkan

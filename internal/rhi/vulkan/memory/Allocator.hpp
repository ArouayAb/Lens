#pragma once

#include <vulkan/vulkan_core.h>
#include "rhi/vulkan/core/Device.hpp"
#include "rhi/vulkan/core/Instance.hpp"
#include "rhi/vulkan/core/VkUtils.hpp"

// VMA's opaque handle; declared here so this header does not need the (large) VMA header.
VK_DEFINE_HANDLE(VmaAllocator)

namespace Lens::Rhi::Vulkan {

    // Wraps the Vulkan Memory Allocator (VMA). GPU memory comes in a few big blocks that must be
    // sub-divided, aligned and matched to a memory type; VMA does that bookkeeping for us.
    class Allocator : Immovable {
    public:
        Allocator(const Instance& instance, const Device& device);
        ~Allocator();

        [[nodiscard]] VmaAllocator handle() const noexcept { return allocator_; }

    private:
        VmaAllocator allocator_{nullptr};
    };

} // Lens::Rhi::Vulkan

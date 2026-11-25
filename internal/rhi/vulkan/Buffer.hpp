#pragma once

#include <vulkan/vulkan_core.h>
#include "util/Log.hpp"
#include <memory>
#include "rhi/vulkan/Allocator.hpp"
#include "rhi/vulkan/Device.hpp"
#include "rhi/vulkan/VkUtils.hpp"

VK_DEFINE_HANDLE(VmaAllocation)

namespace Lens::Rhi::Vulkan {

    enum class BufferMemory {
        DeviceLocal,  // fastest for the GPU, filled through a staging buffer
        HostWritable, // the CPU can write to it directly (uniforms, staging)
        HostReadable, // the GPU writes it and the CPU reads the result (screenshots)
    };

    // A GPU buffer and its memory. Both are released together.
    class Buffer : Immovable {
    public:
        Buffer(const Allocator& allocator, VkDeviceSize size, VkBufferUsageFlags usage, BufferMemory memory);
        ~Buffer();

        [[nodiscard]] VkBuffer handle() const noexcept { return buffer_; }
        [[nodiscard]] VkDeviceSize size() const noexcept { return size_; }

        // Copies bytes out of a HostReadable buffer. Call only after the GPU finished writing it.
        void read(void* destination, VkDeviceSize size, VkDeviceSize offset = 0) const;

        // Copies bytes into a HostWritable buffer.
        void write(const void* data, VkDeviceSize size, VkDeviceSize offset = 0);

        // Creates a DeviceLocal buffer and fills it with data through a temporary staging buffer.
        [[nodiscard]] static std::unique_ptr<Buffer> createDeviceLocal(
                const Allocator& allocator, const Device& device,
                const void* data, VkDeviceSize size, VkBufferUsageFlags usage);

    private:
        VmaAllocator allocator_;
        VkBuffer buffer_{VK_NULL_HANDLE};
        VmaAllocation allocation_{nullptr};
        VkDeviceSize size_;
        void* mapped_{nullptr};
    };

} // Lens::Rhi::Vulkan

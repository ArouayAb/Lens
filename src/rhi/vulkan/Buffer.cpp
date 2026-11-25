#define VMA_STATIC_VULKAN_FUNCTIONS 1
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 0
#include <vk_mem_alloc.h>

#include <lens/rhi/vulkan/Buffer.hpp>

#include <cstring>
#include <stdexcept>

namespace Lens::Rhi::Vulkan {

    Buffer::Buffer(const Allocator& allocator, VkDeviceSize size, VkBufferUsageFlags usage, BufferMemory memory) :
        allocator_(allocator.handle()),
        size_(size)
    {
        VkBufferCreateInfo bufferInfo{};
        bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufferInfo.size = size;
        bufferInfo.usage = usage;
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VmaAllocationCreateInfo allocInfo{};
        allocInfo.usage = VMA_MEMORY_USAGE_AUTO;
        if (memory == BufferMemory::HostWritable) {
            allocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
        } else {
            allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        }

        VmaAllocationInfo resultInfo{};
        LENS_VK_CHECK(vmaCreateBuffer(allocator_, &bufferInfo, &allocInfo, &buffer_, &allocation_, &resultInfo));
        mapped_ = resultInfo.pMappedData; // stays null for DeviceLocal buffers
    }

    Buffer::~Buffer()
    {
        vmaDestroyBuffer(allocator_, buffer_, allocation_);
    }

    void Buffer::write(const void* data, VkDeviceSize size, VkDeviceSize offset)
    {
        if (mapped_ == nullptr) {
            throw std::logic_error("Buffer::write needs a HostWritable buffer");
        }
        if (offset + size > size_) {
            throw std::out_of_range("Buffer::write past the end of the buffer");
        }
        std::memcpy(static_cast<char*>(mapped_) + offset, data, static_cast<size_t>(size));
        // Needed when the memory is not coherent; a cheap no-op otherwise.
        LENS_VK_CHECK(vmaFlushAllocation(allocator_, allocation_, offset, size));
    }

    std::unique_ptr<Buffer> Buffer::createDeviceLocal(
            const Allocator& allocator, const Device& device,
            const void* data, VkDeviceSize size, VkBufferUsageFlags usage)
    {
        Buffer staging(allocator, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, BufferMemory::HostWritable);
        staging.write(data, size);

        auto result = std::make_unique<Buffer>(allocator, size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::DeviceLocal);
        device.immediateSubmit([&](VkCommandBuffer commandBuffer) {
            VkBufferCopy region{};
            region.size = size;
            vkCmdCopyBuffer(commandBuffer, staging.handle(), result->handle(), 1, &region);
        });
        return result;
    }

} // Lens::Rhi::Vulkan

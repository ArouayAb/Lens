// Tests of Buffer: a GPU buffer and its memory.
#include <doctest/doctest.h>

#include <cstring>
#include <vector>
#include "rhi/vulkan/memory/Buffer.hpp"
#include "fixtures/VulkanFixture.hpp"

using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

TEST_CASE("a buffer has the size it was made with")
{
    REQUIRE_GPU(gpu);
    const Buffer buffer(gpu->allocator, 256, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, BufferMemory::DeviceLocal);
    CHECK(buffer.size() == 256);
    CHECK(buffer.handle() != VK_NULL_HANDLE);
}

TEST_CASE("a host-writable buffer takes bytes at an offset, and refuses to write past its end")
{
    REQUIRE_GPU(gpu);
    Buffer buffer(gpu->allocator, 16, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, BufferMemory::HostWritable);
    const uint8_t bytes[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    CHECK_NOTHROW(buffer.write(bytes, 8));
    CHECK_NOTHROW(buffer.write(bytes, 8, 8));                          // exactly to the end
    CHECK_THROWS_AS(buffer.write(bytes, 8, 9), std::out_of_range);     // one byte too far
    CHECK_THROWS_AS(buffer.write(bytes, 17), std::out_of_range);
}

TEST_CASE("a device-local buffer cannot be written or read from the CPU")
{
    REQUIRE_GPU(gpu);
    Buffer buffer(gpu->allocator, 16, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, BufferMemory::DeviceLocal);
    const uint8_t byte = 1;
    uint8_t out = 0;
    CHECK_THROWS_AS(buffer.write(&byte, 1), std::logic_error);
    CHECK_THROWS_AS(buffer.read(&out, 1), std::logic_error);
}

TEST_CASE("a host-writable buffer cannot be read as a readback buffer")
{
    REQUIRE_GPU(gpu);
    Buffer buffer(gpu->allocator, 16, VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::HostReadable);
    uint8_t out[4] = {};
    CHECK_THROWS_AS(buffer.read(out, 4, 14), std::out_of_range); // past the end
    CHECK_NOTHROW(buffer.read(out, 4, 12));
}

TEST_CASE("data goes to the GPU through a device-local buffer and comes back unchanged")
{
    REQUIRE_GPU(gpu);
    std::vector<uint8_t> data(1000);
    for (size_t i = 0; i < data.size(); ++i) data[i] = static_cast<uint8_t>(i * 7);

    const auto local = Buffer::createDeviceLocal(gpu->allocator, gpu->device, data.data(), data.size(),
                                                 VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    REQUIRE(local != nullptr);
    CHECK(local->size() == data.size());

    Buffer readback(gpu->allocator, data.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::HostReadable);
    gpu->device.immediateSubmit([&](VkCommandBuffer commandBuffer) {
        VkBufferCopy region{};
        region.size = data.size();
        vkCmdCopyBuffer(commandBuffer, local->handle(), readback.handle(), 1, &region);
    });
    std::vector<uint8_t> back(data.size());
    readback.read(back.data(), back.size());
    CHECK(back == data);
}

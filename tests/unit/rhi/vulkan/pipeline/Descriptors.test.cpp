// Tests of Descriptors: the layouts, pools and sets that give shaders their resources.
#include <doctest/doctest.h>

#include <array>
#include <stdexcept>
#include <vector>
#include "rhi/vulkan/memory/Buffer.hpp"
#include "rhi/vulkan/pipeline/Descriptors.hpp"
#include "rhi/vulkan/memory/Texture.hpp"
#include "fixtures/VulkanFixture.hpp"

using namespace Lens;
using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

namespace {

    VkDescriptorSetLayoutBinding binding(uint32_t index, VkDescriptorType type)
    {
        VkDescriptorSetLayoutBinding result{};
        result.binding = index;
        result.descriptorType = type;
        result.descriptorCount = 1;
        result.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        return result;
    }

} // namespace

TEST_CASE("a layout for a uniform buffer and a texture can be made, and an empty one too")
{
    REQUIRE_GPU(gpu);
    const std::array<VkDescriptorSetLayoutBinding, 2> bindings{binding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER),
                                                               binding(1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER)};
    const DescriptorSetLayout layout(gpu->device, bindings);
    CHECK(layout.handle() != VK_NULL_HANDLE);
    const DescriptorSetLayout empty(gpu->device, {});
    CHECK(empty.handle() != VK_NULL_HANDLE);
}

TEST_CASE("a pool that is full makes another, so that there is no limit on the sets, and a set that is given back can be used again")
{
    REQUIRE_GPU(gpu);
    const std::array<VkDescriptorSetLayoutBinding, 1> bindings{binding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER)};
    const DescriptorSetLayout layout(gpu->device, bindings);
    DescriptorPool pool(gpu->device, 2, 1, 0); // two sets in a pool

    const DescriptorSetAllocation first = pool.allocate(layout);
    const DescriptorSetAllocation second = pool.allocate(layout);
    CHECK(first.set != VK_NULL_HANDLE);
    CHECK(second.set != VK_NULL_HANDLE);
    CHECK(pool.poolCount() == 1);

    std::vector<DescriptorSetAllocation> more;
    for (int i = 0; i < 5; ++i) more.push_back(pool.allocate(layout));
    for (const DescriptorSetAllocation& set : more) CHECK(set.set != VK_NULL_HANDLE);
    CHECK(pool.poolCount() == 4); // 7 sets in pools of 2

    // Given back, the room is used again and no pool is added.
    for (const DescriptorSetAllocation& set : more) pool.free(set);
    pool.free(first);
    pool.free(second);
    for (int i = 0; i < 7; ++i) CHECK(pool.allocate(layout).set != VK_NULL_HANDLE);
    CHECK(pool.poolCount() == 4);
}

TEST_CASE("a uniform buffer and a texture can be written into a set")
{
    REQUIRE_GPU(gpu);
    const std::array<VkDescriptorSetLayoutBinding, 2> bindings{binding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER),
                                                               binding(1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER)};
    const DescriptorSetLayout layout(gpu->device, bindings);
    DescriptorPool pool(gpu->device, 1, 1, 1);
    const VkDescriptorSet set = pool.allocate(layout).set;

    const Buffer buffer(gpu->allocator, 64, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, BufferMemory::HostWritable);
    const Texture texture(gpu->allocator, gpu->device, ImageData{2, 2, std::vector<uint8_t>(16, 255)}, VK_FORMAT_R8G8B8A8_SRGB, 1, {});
    CHECK_NOTHROW(writeUniformBuffer(gpu->device, set, 0, buffer));
    CHECK_NOTHROW(writeTexture(gpu->device, set, 1, texture));
}

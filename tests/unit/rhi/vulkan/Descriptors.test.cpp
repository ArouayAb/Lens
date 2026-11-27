// Tests of Descriptors: the layouts, pools and sets that give shaders their resources.
#include <doctest/doctest.h>

#include <array>
#include <vector>
#include "rhi/vulkan/Buffer.hpp"
#include "rhi/vulkan/Descriptors.hpp"
#include "rhi/vulkan/Texture.hpp"
#include "VulkanFixture.hpp"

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

TEST_CASE("a pool hands out as many sets as it was made for, and then says it is full")
{
    REQUIRE_GPU(gpu);
    const std::array<VkDescriptorSetLayoutBinding, 1> bindings{binding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER)};
    const DescriptorSetLayout layout(gpu->device, bindings);
    const std::array<VkDescriptorPoolSize, 1> sizes{VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4}};
    const DescriptorPool pool(gpu->device, 2, sizes);

    CHECK(pool.allocate(layout) != VK_NULL_HANDLE);
    CHECK(pool.allocate(layout) != VK_NULL_HANDLE);
    CHECK_THROWS_AS(static_cast<void>(pool.allocate(layout)), std::runtime_error);
}

TEST_CASE("a uniform buffer and a texture can be written into a set")
{
    REQUIRE_GPU(gpu);
    const std::array<VkDescriptorSetLayoutBinding, 2> bindings{binding(0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER),
                                                               binding(1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER)};
    const DescriptorSetLayout layout(gpu->device, bindings);
    const std::array<VkDescriptorPoolSize, 2> sizes{VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1},
                                                    VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1}};
    const DescriptorPool pool(gpu->device, 1, sizes);
    const VkDescriptorSet set = pool.allocate(layout);

    const Buffer buffer(gpu->allocator, 64, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, BufferMemory::HostWritable);
    const Texture texture(gpu->allocator, gpu->device, ImageData{2, 2, std::vector<uint8_t>(16, 255)}, VK_FORMAT_R8G8B8A8_SRGB, 1, {});
    CHECK_NOTHROW(writeUniformBuffer(gpu->device, set, 0, buffer));
    CHECK_NOTHROW(writeTexture(gpu->device, set, 1, texture));
}

// Tests of VulkanResources: buffers, textures, bind groups and pipelines of the Vulkan backend.
#include <doctest/doctest.h>

#include <vector>
#include "rhi/vulkan/VulkanResources.hpp"
#include "VulkanFixture.hpp"

using namespace Lens;
using namespace Lens::Rhi;
using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

TEST_CASE("every format of the rendering interface maps to a Vulkan format and back")
{
    for (const Format format : {Format::Rgba8Srgb, Format::Rgba8Unorm, Format::Bgra8Srgb, Format::Rgba16Float, Format::Depth32Float}) {
        CHECK(fromVk(toVk(format)) == format);
        CHECK(toVk(format) != VK_FORMAT_UNDEFINED);
    }
    CHECK(toVk(Format::Undefined) == VK_FORMAT_UNDEFINED);
    CHECK(fromVk(VK_FORMAT_R32G32B32A32_SFLOAT) == Format::Undefined); // a format the engine does not use yet
}

TEST_CASE("a buffer remembers its size, and writes through to the Vulkan buffer")
{
    REQUIRE_GPU(gpu);
    const float data[2] = {1.0f, 2.0f};
    VulkanBuffer buffer(gpu->allocator, gpu->device, {sizeof(data), BufferUsage::Uniform, MemoryKind::CpuWritable}, data);
    CHECK(buffer.size() == sizeof(data));
    CHECK(buffer.native().size() == sizeof(data));
    CHECK_NOTHROW(buffer.write(&data[1], sizeof(float), sizeof(float)));
}

TEST_CASE("a texture registers itself with the registry while it lives, and leaves it when it is destroyed")
{
    REQUIRE_GPU(gpu);
    ResourceRegistry registry;
    const std::vector<uint8_t> pixels(4 * 4 * 4, 9);
    {
        const VulkanTexture texture(registry, gpu->allocator, gpu->device, {4, 4, Format::Rgba8Srgb, 1, {}}, pixels.data());
        REQUIRE(registry.textures.size() == 1);
        CHECK(registry.textures[0] == &texture);
        CHECK(texture.extent().width == 4);
        CHECK(texture.mipLevels() == 1);
    }
    CHECK(registry.textures.empty());
}

TEST_CASE("a texture that cannot be made leaves nothing in the registry")
{
    REQUIRE_GPU(gpu);
    ResourceRegistry registry;
    const std::vector<uint8_t> pixels(4 * 4 * 4, 9);
    CHECK_THROWS_AS(VulkanTexture(registry, gpu->allocator, gpu->device, {4, 4, Format::Rgba8Srgb, 9, {}}, pixels.data()), std::invalid_argument);
    CHECK(registry.textures.empty());
}

TEST_CASE("a bind group with a texture is in the registry, one with only a buffer is not, and refresh works")
{
    REQUIRE_GPU(gpu);
    ResourceRegistry registry;
    const std::array<VkDescriptorPoolSize, 2> sizes{VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4},
                                                    VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4}};
    const DescriptorPool pool(gpu->device, 4, sizes);

    const VulkanBindGroupLayout textureLayout(gpu->device, {{{0, BindingType::SampledTexture, ShaderStage::Fragment}}});
    const VulkanBindGroupLayout bufferLayout(gpu->device, {{{0, BindingType::UniformBuffer, ShaderStage::Fragment}}});
    CHECK(textureLayout.bindings().size() == 1);
    CHECK(textureLayout.native().handle() != VK_NULL_HANDLE);

    const std::vector<uint8_t> pixels(2 * 2 * 4, 1);
    const VulkanTexture texture(registry, gpu->allocator, gpu->device, {2, 2, Format::Rgba8Srgb, 1, {}}, pixels.data());
    const VulkanBuffer buffer(gpu->allocator, gpu->device, {16, BufferUsage::Uniform, MemoryKind::CpuWritable}, nullptr);

    const BindGroupEntry textureEntry{0, nullptr, &texture};
    const BindGroupEntry bufferEntry{0, &buffer, nullptr};
    {
        VulkanBindGroup withTexture(registry, gpu->device, pool, textureLayout, {&textureEntry, 1});
        VulkanBindGroup withBuffer(registry, gpu->device, pool, bufferLayout, {&bufferEntry, 1});
        CHECK(withTexture.native() != VK_NULL_HANDLE);
        CHECK(registry.bindGroups.size() == 1);
        CHECK(registry.bindGroups[0] == &withTexture);
        CHECK_NOTHROW(withTexture.refresh());
        CHECK_NOTHROW(withBuffer.refresh()); // nothing to rewrite
    }
    CHECK(registry.bindGroups.empty());
}

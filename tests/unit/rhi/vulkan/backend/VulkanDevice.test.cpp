// Tests of VulkanDevice: the Vulkan implementation of the rendering interface.
#include <doctest/doctest.h>

#include <string>
#include <vector>
#include "rhi/null/NullDevice.hpp"
#include "rhi/vulkan/backend/VulkanDevice.hpp"
#include "fixtures/VulkanDeviceFixture.hpp"

using namespace Lens;
using namespace Lens::Rhi;
using namespace LensTest;

TEST_CASE("the device names its GPU and reports what it can do")
{
    REQUIRE_VULKAN_DEVICE(device);
    CHECK_FALSE(device->name().empty());
    CHECK(device->maxAnisotropy() >= 1.0f);
    CHECK((device->sampleCounts() & 1u) != 0);
    const MemoryUsage usage = device->memoryUsage();
    CHECK(usage.budget >= usage.used);
}

TEST_CASE("memory use grows with what is created and shrinks when it is destroyed")
{
    REQUIRE_VULKAN_DEVICE(device);
    const uint64_t before = device->memoryUsage().used;
    {
        const auto buffer = device->createBuffer({1 << 20, BufferUsage::Vertex, MemoryKind::GpuOnly}, nullptr);
        CHECK(device->memoryUsage().used >= before + (1 << 20));
    }
    CHECK(device->memoryUsage().used <= before + 4096); // a little slack: the allocator keeps small bookkeeping
}

TEST_CASE("a buffer can be filled when it is made, or written to later when the CPU may write it")
{
    REQUIRE_VULKAN_DEVICE(device);
    const float data[4] = {1, 2, 3, 4};
    const auto gpuOnly = device->createBuffer({sizeof(data), BufferUsage::Vertex, MemoryKind::GpuOnly}, data);
    CHECK(gpuOnly->size() == sizeof(data));

    const auto empty = device->createBuffer({64, BufferUsage::Index, MemoryKind::GpuOnly}, nullptr);
    CHECK(empty->size() == 64);

    const auto writable = device->createBuffer({sizeof(data), BufferUsage::Uniform, MemoryKind::CpuWritable}, data);
    CHECK_NOTHROW(writable->write(data, sizeof(data)));
    CHECK_THROWS_AS(writable->write(data, sizeof(data), 8), std::out_of_range);
    CHECK_THROWS_AS(gpuOnly->write(data, sizeof(data)), std::logic_error); // not mapped
}

TEST_CASE("a texture keeps its extent and gets a full mip chain when it is asked for one")
{
    REQUIRE_VULKAN_DEVICE(device);
    const std::vector<uint8_t> pixels(32 * 16 * 4, 200);
    TextureDesc desc;
    desc.width = 32;
    desc.height = 16;
    desc.mipLevels = 0; // the full chain
    const auto texture = device->createTexture(desc, pixels.data());
    CHECK(texture->extent().width == 32);
    CHECK(texture->extent().height == 16);
    CHECK(texture->mipLevels() == fullMipChain(32, 16));

    desc.mipLevels = fullMipChain(32, 16) + 1;
    CHECK_THROWS_AS(static_cast<void>(device->createTexture(desc, pixels.data())), std::invalid_argument);
}

TEST_CASE("bind groups are checked against their layout")
{
    REQUIRE_VULKAN_DEVICE(device);
    const auto layout = device->createBindGroupLayout({{{0, BindingType::UniformBuffer, ShaderStage::Fragment},
                                                        {1, BindingType::SampledTexture, ShaderStage::Fragment}}});
    const auto buffer = device->createBuffer({64, BufferUsage::Uniform, MemoryKind::CpuWritable});
    const std::vector<uint8_t> pixels(4 * 4 * 4, 255);
    const auto texture = device->createTexture({4, 4, Format::Rgba8Srgb, 1, {}}, pixels.data());

    const BindGroupEntry good[] = {{0, buffer.get(), nullptr}, {1, nullptr, texture.get()}};
    CHECK_NOTHROW(static_cast<void>(device->createBindGroup(*layout, good)));

    const BindGroupEntry unknownBinding[] = {{7, buffer.get(), nullptr}};
    CHECK_THROWS_WITH_AS(static_cast<void>(device->createBindGroup(*layout, unknownBinding)), doctest::Contains("does not have"), std::invalid_argument);
    const BindGroupEntry noBuffer[] = {{0, nullptr, nullptr}};
    CHECK_THROWS_WITH_AS(static_cast<void>(device->createBindGroup(*layout, noBuffer)), doctest::Contains("without a buffer"), std::invalid_argument);
    const BindGroupEntry noTexture[] = {{1, nullptr, nullptr}};
    CHECK_THROWS_WITH_AS(static_cast<void>(device->createBindGroup(*layout, noTexture)), doctest::Contains("without a texture"), std::invalid_argument);
}

TEST_CASE("resources of another backend are refused")
{
    REQUIRE_VULKAN_DEVICE(device);
    Null::NullDevice other;
    const auto foreignLayout = other.createBindGroupLayout({{{0, BindingType::UniformBuffer, ShaderStage::Fragment}}});
    CHECK_THROWS_WITH_AS(static_cast<void>(device->createBindGroup(*foreignLayout, {})), doctest::Contains("different graphics backend"), std::invalid_argument);

    const auto layout = device->createBindGroupLayout({{{0, BindingType::UniformBuffer, ShaderStage::Fragment}}});
    const auto foreignBuffer = other.createBuffer({16, BufferUsage::Uniform, MemoryKind::CpuWritable}, nullptr);
    const BindGroupEntry entries[] = {{0, foreignBuffer.get(), nullptr}};
    CHECK_THROWS_WITH_AS(static_cast<void>(device->createBindGroup(*layout, entries)), doctest::Contains("different graphics backend"), std::invalid_argument);
}

TEST_CASE("the anisotropy ceiling is applied to textures that exist, and a ceiling below one is refused")
{
    REQUIRE_VULKAN_DEVICE(device);
    const std::vector<uint8_t> pixels(8 * 8 * 4, 255);
    TextureDesc desc{8, 8, Format::Rgba8Srgb, 0, {}};
    desc.sampler.anisotropy = 16.0f;
    const auto texture = device->createTexture(desc, pixels.data());
    const auto layout = device->createBindGroupLayout({{{0, BindingType::SampledTexture, ShaderStage::Fragment}}});
    const BindGroupEntry entry{0, nullptr, texture.get()};
    const auto group = device->createBindGroup(*layout, {&entry, 1}); // its descriptor must be rewritten too

    CHECK_NOTHROW(device->setAnisotropyCeiling(1.0f));
    CHECK_NOTHROW(device->setAnisotropyCeiling(1.0f)); // already there
    CHECK_NOTHROW(device->setAnisotropyCeiling(8.0f));
    CHECK_THROWS_AS(device->setAnisotropyCeiling(0.5f), std::invalid_argument);
    device->setAnisotropyCeiling(16.0f);
}

TEST_CASE("render textures accept the sample counts the GPU has, and nothing else")
{
    REQUIRE_VULKAN_DEVICE(device);
    const auto make = [&](uint32_t samples) {
        RenderTextureDesc desc;
        desc.extent = {16, 16};
        desc.samples = samples;
        return device->createRenderTexture(desc);
    };
    CHECK_NOTHROW(static_cast<void>(make(1)));
    CHECK_THROWS_WITH_AS(static_cast<void>(make(3)), doctest::Contains("3 samples"), std::invalid_argument); // not a power of two
    CHECK_THROWS_AS(static_cast<void>(make(16)), std::invalid_argument);                                      // nobody has 16
}

TEST_CASE("a window target needs the window the device was made for")
{
    REQUIRE_VULKAN_DEVICE(device); // made without a window
    NativeWindow window;
    int dummy = 0;
    window.handle = &dummy;
    CHECK_THROWS_WITH_AS(static_cast<void>(device->createWindowTarget(window)), doctest::Contains("the window the device was created with"), std::logic_error);
}

TEST_CASE("a pipeline can be made for the mesh shader, and an unknown shader is refused with the list of known ones")
{
    REQUIRE_VULKAN_DEVICE(device);
    const auto frame = device->createBindGroupLayout({{{0, BindingType::UniformBuffer, ShaderStage::Vertex | ShaderStage::Fragment},
                                                       {1, BindingType::SampledTexture, ShaderStage::Fragment},
                                                              {2, BindingType::SampledTexture, ShaderStage::Fragment},
                                                              {3, BindingType::SampledTexture, ShaderStage::Fragment},
                                                              {4, BindingType::SampledTexture, ShaderStage::Fragment},
                                                              {5, BindingType::SampledTexture, ShaderStage::Fragment},
                                                              {6, BindingType::SampledTexture, ShaderStage::Fragment}}}); // the uniforms, the shadow map, the two cubes, the occlusion, the probes and the global illumination
    const auto material = device->createBindGroupLayout({{{0, BindingType::UniformBuffer, ShaderStage::Fragment},
                                                          {1, BindingType::SampledTexture, ShaderStage::Fragment},
                                                          {2, BindingType::SampledTexture, ShaderStage::Fragment},
                                                          {3, BindingType::SampledTexture, ShaderStage::Fragment},
                                                          {4, BindingType::SampledTexture, ShaderStage::Fragment},
                                                          {5, BindingType::SampledTexture, ShaderStage::Fragment}}});
    PipelineDesc desc;
    desc.shader = "mesh";
    desc.colorFormat = Format::Rgba8Srgb;
    desc.depthFormat = Format::Depth32Float;
    desc.bindGroupLayouts = {frame.get(), material.get()};
    desc.instanceLayout.stride = 80; // the model matrix, as four columns at the inputs 4 to 7, and the fade at 8
    for (uint32_t column = 0; column < 5; ++column) desc.instanceLayout.attributes.push_back({4 + column, VertexFormat::Float4, column * 16});
    CHECK_NOTHROW(static_cast<void>(device->createPipeline(desc)));

    desc.shader = "nothing";
    CHECK_THROWS_WITH_AS(static_cast<void>(device->createPipeline(desc)), doctest::Contains("mesh"), std::out_of_range);
}

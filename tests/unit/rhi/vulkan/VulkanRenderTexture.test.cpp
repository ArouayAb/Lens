// Tests of VulkanRenderTexture: the images behind a render texture, and what a frame with passes into it does on a real GPU.
#include <doctest/doctest.h>

#include "rhi/vulkan/VulkanRenderTexture.hpp"
#include "VulkanDeviceFixture.hpp"
#include "VulkanFixture.hpp"

using namespace Lens;
using namespace Lens::Rhi;
using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

TEST_CASE("a render texture has the image that is read, and a depth image only if asked for")
{
    REQUIRE_GPU(gpu);
    RenderTextureDesc desc;
    desc.extent = {64, 32};
    {
        const VulkanRenderTexture plain(gpu->allocator, gpu->device, desc);
        CHECK(plain.extent() == Extent{64, 32});
        CHECK(plain.mipLevels() == 1);
        CHECK(plain.colorFormat() == Format::Rgba16Float);
        CHECK(plain.readImage().format() == VK_FORMAT_R16G16B16A16_SFLOAT);
        CHECK(plain.multisampled() == nullptr);
        CHECK(plain.depth() == nullptr);
        CHECK(plain.sampler() != VK_NULL_HANDLE);
    }
    desc.depthFormat = Format::Depth32Float;
    const VulkanRenderTexture withDepth(gpu->allocator, gpu->device, desc);
    REQUIRE(withDepth.depth() != nullptr);
    CHECK(withDepth.depth()->format() == VK_FORMAT_D32_SFLOAT);
    CHECK(withDepth.depthFormat() == Format::Depth32Float);
}

TEST_CASE("an anti-aliased render texture draws into a multisampled image and is read from the averaged one")
{
    REQUIRE_GPU(gpu);
    RenderTextureDesc desc;
    desc.extent = {32, 32};
    desc.depthFormat = Format::Depth32Float;
    desc.samples = 4;
    if ((gpu->device.sampleCounts() & desc.samples) == 0) {
        MESSAGE("This GPU has no 4x anti-aliasing, test skipped");
        return;
    }
    const VulkanRenderTexture texture(gpu->allocator, gpu->device, desc);
    CHECK(texture.samples() == 4);
    REQUIRE(texture.multisampled() != nullptr);
    CHECK(texture.multisampled()->extent().width == 32);
    CHECK(texture.readImage().handle() != texture.multisampled()->handle());
}

TEST_CASE("a render texture needs a size, formats it can have, and a sample count the GPU does")
{
    REQUIRE_GPU(gpu);
    const auto make = [&](auto change) {
        RenderTextureDesc desc;
        desc.extent = {16, 16};
        change(desc);
        return std::make_unique<VulkanRenderTexture>(gpu->allocator, gpu->device, desc);
    };
    CHECK_NOTHROW(static_cast<void>(make([](RenderTextureDesc&) {})));
    CHECK_THROWS_AS(static_cast<void>(make([](RenderTextureDesc& d) { d.extent = {0, 16}; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](RenderTextureDesc& d) { d.colorFormat = Format::Depth32Float; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](RenderTextureDesc& d) { d.depthFormat = Format::Rgba8Srgb; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](RenderTextureDesc& d) { d.samples = 3; })), std::invalid_argument);
}

TEST_CASE("a frame can draw into render textures, read them through a bind group and finish, on a real GPU")
{
    REQUIRE_VULKAN_DEVICE(device);
    auto target = device->createOffscreenTarget({32, 32});

    RenderTextureDesc scene;
    scene.extent = {32, 32};
    scene.depthFormat = Format::Depth32Float;
    scene.samples = (device->sampleCounts() & 4u) != 0 ? 4 : 1;
    auto hdr = device->createRenderTexture(scene);
    RenderTextureDesc simple;
    simple.extent = {16, 16};
    simple.colorFormat = Format::Rgba8Unorm;
    auto second = device->createRenderTexture(simple);

    // A bind group over the texture is made like one over any texture.
    const auto layout = device->createBindGroupLayout({{{0, BindingType::SampledTexture, ShaderStage::Fragment}}});
    const BindGroupEntry entry{0, nullptr, hdr.get()};
    CHECK_NOTHROW(static_cast<void>(device->createBindGroup(*layout, {&entry, 1})));

    // Several frames: each one draws into the textures again after the previous frame read them (the barriers order that).
    for (int frame = 0; frame < 3; ++frame) {
        CommandList* commands = target->beginFrame();
        REQUIRE(commands != nullptr);
        commands->beginRendering(*hdr, {{4.0f, 2.0f, 0.5f, 1.0f}, 1.0f}); // values above 1 are fine in a float texture
        commands->endRendering();
        commands->beginRendering(*second, {{0.25f, 0.5f, 0.75f, 1.0f}, 1.0f});
        commands->endRendering();
        commands->beginRendering({{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
        commands->endRendering();
        target->endFrame();
    }
    CHECK_NOTHROW(static_cast<void>(target->readback())); // waits for the GPU: a layout or ordering mistake would surface here
}

TEST_CASE("a render texture from another backend is refused by the Vulkan command list")
{
    REQUIRE_VULKAN_DEVICE(device);
    auto target = device->createOffscreenTarget({16, 16});
    struct Foreign final : RenderTexture {
        Extent extent() const noexcept override { return {1, 1}; }
        uint32_t mipLevels() const noexcept override { return 1; }
        Format colorFormat() const noexcept override { return Format::Rgba16Float; }
        Format depthFormat() const noexcept override { return Format::Undefined; }
        uint32_t samples() const noexcept override { return 1; }
        bool isCube() const noexcept override { return false; }
    } foreign;
    CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    CHECK_THROWS_AS(commands->beginRendering(foreign, {}), std::invalid_argument);
    target->endFrame();
}

TEST_CASE("a depth texture is only a depth image that shaders can read, and is refused with colour or with several samples")
{
    REQUIRE_GPU(gpu);
    RenderTextureDesc desc;
    desc.extent = {64, 64};
    desc.colorFormat = Format::Undefined;
    desc.depthFormat = Format::Depth32Float;
    const VulkanRenderTexture depthTexture(gpu->allocator, gpu->device, desc);
    CHECK(depthTexture.color() == nullptr);
    REQUIRE(depthTexture.depth() != nullptr);
    CHECK(&depthTexture.readImage() == depthTexture.depth()); // what a shader reads is the depth
    CHECK(depthTexture.sampler() != VK_NULL_HANDLE);

    desc.depthFormat = Format::Undefined;
    CHECK_THROWS_AS(static_cast<void>(VulkanRenderTexture(gpu->allocator, gpu->device, desc)), std::invalid_argument);
    desc.depthFormat = Format::Depth32Float;
    desc.samples = 2;
    CHECK_THROWS_AS(static_cast<void>(VulkanRenderTexture(gpu->allocator, gpu->device, desc)), std::invalid_argument);
}

TEST_CASE("a frame can draw depth into a shadow map and read it through a bind group, over several frames, on a real GPU")
{
    REQUIRE_VULKAN_DEVICE(device);
    auto target = device->createOffscreenTarget({16, 16});
    RenderTextureDesc desc;
    desc.extent = {64, 64};
    desc.colorFormat = Format::Undefined;
    desc.depthFormat = Format::Depth32Float;
    auto shadowMap = device->createRenderTexture(desc);
    const auto layout = device->createBindGroupLayout({{{0, BindingType::SampledTexture, ShaderStage::Fragment}}});
    const BindGroupEntry entry{0, nullptr, shadowMap.get()};
    CHECK_NOTHROW(static_cast<void>(device->createBindGroup(*layout, {&entry, 1})));

    for (int frame = 0; frame < 3; ++frame) {
        CommandList* commands = target->beginFrame();
        REQUIRE(commands != nullptr);
        commands->beginRendering(*shadowMap, {{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f}); // depth only: cleared, nothing drawn
        commands->endRendering();
        commands->beginRendering({{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
        commands->endRendering();
        target->endFrame();
    }
    CHECK_NOTHROW(static_cast<void>(target->readback())); // waits for the GPU: the layout changes of a depth texture were valid
}

TEST_CASE("a cube texture has a cube view, a view for every face and mip level, and a sampler that blends between levels")
{
    REQUIRE_GPU(gpu);
    RenderTextureDesc desc;
    desc.extent = {32, 32};
    desc.cube = true;
    desc.mipLevels = 4;
    const VulkanRenderTexture cube(gpu->allocator, gpu->device, desc);
    CHECK(cube.isCube());
    CHECK(cube.mipLevels() == 4);
    CHECK(cube.sampler() != VK_NULL_HANDLE);
    for (uint32_t face = 0; face < 6; ++face) {
        for (uint32_t mip = 0; mip < 4; ++mip) CHECK(cube.faceView(face, mip) != VK_NULL_HANDLE);
    }
    CHECK_THROWS_AS(static_cast<void>(cube.faceView(6, 0)), std::out_of_range);
}

TEST_CASE("a cube texture is refused with a depth buffer, with a rectangle, with several samples or with too many levels")
{
    REQUIRE_GPU(gpu);
    const auto make = [&](auto change) {
        RenderTextureDesc desc;
        desc.extent = {16, 16};
        desc.cube = true;
        change(desc);
        return std::make_unique<VulkanRenderTexture>(gpu->allocator, gpu->device, desc);
    };
    CHECK_NOTHROW(static_cast<void>(make([](RenderTextureDesc&) {})));
    CHECK_THROWS_AS(static_cast<void>(make([](RenderTextureDesc& d) { d.depthFormat = Format::Depth32Float; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](RenderTextureDesc& d) { d.extent = {16, 8}; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](RenderTextureDesc& d) { d.mipLevels = 9; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](RenderTextureDesc& d) { d.cube = false; d.mipLevels = 2; })), std::invalid_argument);
}

TEST_CASE("a frame can draw every face and mip level of a cube, and then read it through a bind group, on a real GPU")
{
    REQUIRE_VULKAN_DEVICE(device);
    auto target = device->createOffscreenTarget({16, 16});
    RenderTextureDesc desc;
    desc.extent = {16, 16};
    desc.cube = true;
    desc.mipLevels = 3;
    const auto cube = device->createRenderTexture(desc);
    const auto layout = device->createBindGroupLayout({{{0, BindingType::SampledTexture, ShaderStage::Fragment}}});
    const BindGroupEntry entry{0, nullptr, cube.get()};
    CHECK_NOTHROW(static_cast<void>(device->createBindGroup(*layout, {&entry, 1})));

    for (int frame = 0; frame < 2; ++frame) { // the second frame draws over what the first one left readable
        CommandList* commands = target->beginFrame();
        REQUIRE(commands != nullptr);
        for (uint32_t face = 0; face < 6; ++face) {
            for (uint32_t mip = 0; mip < 3; ++mip) {
                commands->beginRendering(*cube, face, mip, {{static_cast<float>(face), 0.5f, 0.25f, 1.0f}, 1.0f});
                commands->endRendering();
            }
        }
        commands->beginRendering({{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
        commands->endRendering();
        target->endFrame();
    }
    CHECK_NOTHROW(static_cast<void>(target->readback())); // waits for the GPU: the layout changes of every face and level were valid
}


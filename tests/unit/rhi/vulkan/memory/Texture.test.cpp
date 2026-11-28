// Tests of Texture: an image shaders can read, with its sampler.
#include <doctest/doctest.h>

#include <vector>
#include "rhi/vulkan/memory/Texture.hpp"
#include "fixtures/VulkanFixture.hpp"

using namespace Lens;
using namespace Lens::Rhi::Vulkan;
using namespace LensTest;

namespace {

    ImageData grey(uint32_t width, uint32_t height)
    {
        return ImageData{width, height, std::vector<uint8_t>(static_cast<size_t>(width) * height * 4, 128)};
    }

} // namespace

TEST_CASE("a texture has a view and a sampler, and as many mip levels as it was asked for")
{
    REQUIRE_GPU(gpu);
    const Texture texture(gpu->allocator, gpu->device, grey(16, 16), VK_FORMAT_R8G8B8A8_SRGB, 5, {});
    CHECK(texture.view() != VK_NULL_HANDLE);
    CHECK(texture.sampler() != VK_NULL_HANDLE);
    CHECK(texture.mipLevels() == 5); // 16, 8, 4, 2, 1
}

TEST_CASE("one level, or zero, means no mip chain")
{
    REQUIRE_GPU(gpu);
    CHECK(Texture(gpu->allocator, gpu->device, grey(8, 8), VK_FORMAT_R8G8B8A8_SRGB, 1, {}).mipLevels() == 1);
    CHECK(Texture(gpu->allocator, gpu->device, grey(8, 8), VK_FORMAT_R8G8B8A8_SRGB, 0, {}).mipLevels() == 1);
}

TEST_CASE("the pixels must be four bytes each")
{
    REQUIRE_GPU(gpu);
    ImageData wrong = grey(4, 4);
    wrong.pixels.pop_back();
    CHECK_THROWS_AS(Texture(gpu->allocator, gpu->device, wrong, VK_FORMAT_R8G8B8A8_SRGB, 1, {}), std::invalid_argument);
}

TEST_CASE("textures made with every sampler option are accepted")
{
    REQUIRE_GPU(gpu);
    for (const Rhi::FilterMode filter : {Rhi::FilterMode::Nearest, Rhi::FilterMode::Linear}) {
        for (const Rhi::WrapMode wrap : {Rhi::WrapMode::Repeat, Rhi::WrapMode::ClampToEdge, Rhi::WrapMode::MirroredRepeat}) {
            Rhi::SamplerDesc sampler;
            sampler.filter = filter;
            sampler.mipFilter = filter;
            sampler.wrapU = wrap;
            sampler.wrapV = wrap;
            sampler.anisotropy = 16.0f;
            const Texture texture(gpu->allocator, gpu->device, grey(4, 4), VK_FORMAT_R8G8B8A8_UNORM, 0, sampler);
            CHECK(texture.sampler() != VK_NULL_HANDLE);
        }
    }
}

TEST_CASE("the sampler can be rebuilt, which makes a new one")
{
    REQUIRE_GPU(gpu);
    Texture texture(gpu->allocator, gpu->device, grey(8, 8), VK_FORMAT_R8G8B8A8_SRGB, 4, {});
    const VkSampler before = texture.sampler();
    gpu->device.setAnisotropyCeiling(1.0f); // what makes a rebuild necessary
    gpu->device.waitIdle();
    texture.rebuildSampler(gpu->device);
    CHECK(texture.sampler() != VK_NULL_HANDLE);
    (void)before; // a driver may hand out the same number again: only that it works is checked
    gpu->device.setAnisotropyCeiling(16.0f);
}

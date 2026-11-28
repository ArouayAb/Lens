// Tests of Material: what a surface looks like: its numbers (in a small uniform buffer) and its textures, in one bind group the draw call binds ...
#include <doctest/doctest.h>

#include "engine/assets/AssetsImpl.hpp"
#include "rhi/null/NullDevice.hpp"
#include "engine/materials/Material.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("texture options become a texture description")
{
    const ImageData image{64, 64, std::vector<uint8_t>(64 * 64 * 4, 0)};

    const Rhi::TextureDesc defaults = textureDesc(image, TextureOptions{});
    CHECK(defaults.mipLevels == 0); // the full chain
    CHECK(defaults.sampler.filter == Rhi::FilterMode::Linear);
    CHECK(defaults.sampler.wrapU == Rhi::WrapMode::Repeat);
    CHECK(defaults.sampler.anisotropy == doctest::Approx(16.0f));
    CHECK(defaults.format == Rhi::Format::Rgba8Srgb);

    TextureOptions pixelArt;
    pixelArt.mipmaps = false;
    pixelArt.filter = TextureFilter::Nearest;
    pixelArt.wrapU = TextureWrap::Clamp;
    pixelArt.wrapV = TextureWrap::Mirror;
    pixelArt.anisotropy = 0.0f; // nonsense is turned into "off", not an error
    const Rhi::TextureDesc crisp = textureDesc(image, pixelArt);
    CHECK(crisp.mipLevels == 1);
    CHECK(crisp.sampler.filter == Rhi::FilterMode::Nearest);
    CHECK(crisp.sampler.mipFilter == Rhi::FilterMode::Nearest);
    CHECK(crisp.sampler.wrapU == Rhi::WrapMode::ClampToEdge);
    CHECK(crisp.sampler.wrapV == Rhi::WrapMode::MirroredRepeat);
    CHECK(crisp.sampler.anisotropy == doctest::Approx(1.0f));
}

TEST_CASE("materials get mip levels unless the options say otherwise")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const size_t before = device.stats().textureMipLevels;
    const ImageData image{8, 8, std::vector<uint8_t>(8 * 8 * 4, 128)};

    assets.addMaterial(image, "mips");
    CHECK(device.stats().textureMipLevels == before + 4); // 8, 4, 2, 1

    TextureOptions none;
    none.mipmaps = false;
    assets.addMaterial(image, "flat", none);
    CHECK(device.stats().textureMipLevels == before + 4 + 1);
}

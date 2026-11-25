// Tests of AssetsImpl.
#include <doctest/doctest.h>

#include "engine/AssetsImpl.hpp"
#include "rhi/null/NullDevice.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("asking for an asset that does not exist throws")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    CHECK_THROWS_AS(static_cast<void>(assets.mesh(MeshHandle{})), std::out_of_range);
    CHECK_THROWS_AS(static_cast<void>(assets.material(MaterialHandle{99})), std::out_of_range);
    CHECK_NOTHROW(static_cast<void>(assets.material(assets.defaultMaterial())));
}

TEST_CASE("assets know how much GPU memory they use")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const uint64_t meshesBefore = assets.meshBytes();
    const uint64_t texturesBefore = assets.textureBytes();

    assets.addMaterial(ImageData{8, 8, std::vector<uint8_t>(8 * 8 * 4, 1)}, "eight");
    CHECK(assets.textureBytes() == texturesBefore + (64 + 16 + 4 + 1) * 4);

    MeshData triangle;
    triangle.vertices = {{{0, 0, 0}, {0, 0, 1}, {0, 0}}, {{1, 0, 0}, {0, 0, 1}, {1, 0}}, {{0, 1, 0}, {0, 0, 1}, {0, 1}}};
    triangle.indices = {0, 1, 2};
    assets.addMesh(triangle, "triangle");
    CHECK(assets.meshBytes() == meshesBefore + 3 * sizeof(Vertex) + 3 * sizeof(uint32_t));
}

TEST_CASE("materials are made from a description, share textures, and bring numbers back into range")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const size_t texturesBefore = assets.textureCount();
    const size_t buffersBefore = device.stats().buffers;
    const uint64_t bytesBefore = assets.textureBytes();

    const TextureHandle picture = assets.addTexture(ImageData{4, 4, std::vector<uint8_t>(64, 200)}, ColorSpace::Srgb, "bricks");
    CHECK(assets.textureCount() == texturesBefore + 1);
    CHECK(assets.textureBytes() == bytesBefore + (16 + 4 + 1) * 4); // 4x4, 2x2 and 1x1

    MaterialDesc desc;
    desc.baseColorTexture = picture;
    desc.roughness = 1.5f;
    desc.metallic = -1.0f;
    desc.alphaCutoff = 3.0f;
    const MaterialHandle first = assets.addMaterial(desc, "first");
    desc.baseColor = {1.0f, 0.0f, 0.0f, 1.0f};
    const MaterialHandle second = assets.addMaterial(desc, "second");

    // Two materials use the same picture: nothing was uploaded for the second one, except its own numbers.
    CHECK(assets.textureCount() == texturesBefore + 1);
    CHECK(device.stats().buffers == buffersBefore + 2);
    CHECK(assets.material(first).description().roughness == 1.0f);
    CHECK(assets.material(first).description().metallic == 0.0f);
    CHECK(assets.material(first).description().alphaCutoff == 1.0f);
    CHECK(assets.material(second).description().baseColor.r == 1.0f);
    CHECK(assets.findMaterial("second") == second);

    // A handle that is not one of these assets' textures is refused.
    MaterialDesc broken;
    broken.normalTexture = TextureHandle{9999};
    CHECK_THROWS_AS(static_cast<void>(assets.addMaterial(broken)), std::invalid_argument);
}

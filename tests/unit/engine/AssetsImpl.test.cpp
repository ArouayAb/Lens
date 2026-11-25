// Tests of AssetsImpl: owns the meshes, materials and models.
#include <doctest/doctest.h>

#include <string>
#include <vector>
#include <lens/Api.hpp>
#include "engine/AssetsImpl.hpp"
#include "util/Errors.hpp"
#include "TestResources.hpp"
#include "rhi/null/NullDevice.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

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

namespace {

    ImageData pixels(uint32_t width, uint32_t height, uint8_t value = 200)
    {
        return ImageData{width, height, std::vector<uint8_t>(static_cast<size_t>(width) * height * 4, value)};
    }

    MeshData triangle()
    {
        MeshData mesh;
        mesh.vertices = {{{0, 0, 0}, {0, 0, 1}, {0, 0}}, {{1, 0, 0}, {0, 0, 1}, {1, 0}}, {{0, 1, 0}, {0, 0, 1}, {0, 1}}};
        mesh.indices = {0, 1, 2};
        return mesh;
    }

} // namespace

TEST_CASE("a new assets object has the built-in cube, white and checker materials, and three stand-in textures")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    CHECK(assets.cube().valid());
    CHECK(assets.whiteMaterial().valid());
    CHECK(assets.checkerMaterial().valid());
    CHECK(assets.defaultMaterial() == assets.whiteMaterial());
    CHECK(assets.findMesh("cube") == assets.cube());
    CHECK(assets.findMaterial("white") == assets.whiteMaterial());
    CHECK(assets.findMaterial("checker") == assets.checkerMaterial());
    CHECK(assets.meshCount() == 1);
    CHECK(assets.materialCount() == 2);
    CHECK(assets.textureCount() == 4); // white colour, white data, flat normal, and the checkerboard
}

TEST_CASE("a mesh is checked before it is uploaded")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);

    MeshData empty;
    CHECK_THROWS_WITH_AS(assets.addMesh(empty), doctest::Contains("at least one vertex"), std::invalid_argument);

    MeshData broken = triangle();
    broken.indices = {0, 1, 7}; // past the last vertex
    CHECK_THROWS_WITH_AS(assets.addMesh(broken), doctest::Contains("past the last vertex"), std::invalid_argument);

    const size_t before = assets.meshCount();
    const MeshHandle handle = assets.addMesh(triangle(), "tri");
    CHECK(assets.meshCount() == before + 1);
    CHECK(assets.findMesh("tri") == handle);
    CHECK(assets.mesh(handle).indexCount() == 3);
    CHECK_FALSE(assets.findMesh("nothing").valid());
    CHECK_FALSE(assets.findMesh(nullptr).valid());
}

TEST_CASE("the public mesh function reports mistakes instead of throwing")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const MeshData mesh = triangle();

    setLastError("");
    CHECK_FALSE(assets.createMesh(nullptr, 3, mesh.indices.data(), 3).valid());
    CHECK_FALSE(std::string(lastError()).empty());

    const uint32_t outside[3] = {0, 1, 9};
    setLastError("");
    CHECK_FALSE(assets.createMesh(mesh.vertices.data(), 3, outside, 3).valid());
    CHECK_FALSE(std::string(lastError()).empty());

    const MeshHandle good = assets.createMesh(mesh.vertices.data(), 3, mesh.indices.data(), 3, "good");
    CHECK(good.valid());
    CHECK(assets.findMesh("good") == good);
}

TEST_CASE("a texture needs four bytes per pixel, and is found again by name")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);

    CHECK_THROWS_AS(assets.addTexture(pixels(0, 4), ColorSpace::Srgb), std::invalid_argument);
    ImageData wrong = pixels(4, 4);
    wrong.pixels.pop_back();
    CHECK_THROWS_AS(assets.addTexture(wrong, ColorSpace::Srgb), std::invalid_argument);

    const TextureHandle handle = assets.addTexture(pixels(4, 2), ColorSpace::Linear, "grey");
    CHECK(assets.findTexture("grey") == handle);
    CHECK_FALSE(assets.findTexture("other").valid());
    CHECK(assets.texture(handle).extent().width == 4);
    CHECK(assets.texture(handle).extent().height == 2);
    CHECK_THROWS_AS(static_cast<void>(assets.texture(TextureHandle{})), std::out_of_range);
    CHECK_THROWS_AS(static_cast<void>(assets.texture(TextureHandle{9999})), std::out_of_range);
}

TEST_CASE("the public texture functions report mistakes and make textures")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const std::vector<uint8_t> bytes(2 * 2 * 4, 90);

    setLastError("");
    CHECK_FALSE(assets.createTexture(2, 2, nullptr, ColorSpace::Srgb, "x", TextureOptions{}).valid());
    CHECK_FALSE(std::string(lastError()).empty());

    const TextureHandle made = assets.createTexture(2, 2, bytes.data(), ColorSpace::Srgb, "made", TextureOptions{});
    CHECK(made.valid());
    CHECK(assets.findTexture("made") == made);

    setLastError("");
    CHECK_FALSE(assets.loadTexture(nullptr, ColorSpace::Srgb, "x", TextureOptions{}).valid());
    CHECK_FALSE(std::string(lastError()).empty());
    setLastError("");
    CHECK_FALSE(assets.loadTexture("/definitely/not/here.png", ColorSpace::Srgb, "x", TextureOptions{}).valid());
    CHECK(std::string(lastError()).find("here.png") != std::string::npos);

    const TextureHandle loaded = assets.loadTexture(checkerImage, ColorSpace::Linear, "checker.file", TextureOptions{});
    CHECK(loaded.valid());
    CHECK(assets.texture(loaded).extent().width > 1);
}

TEST_CASE("the simple material functions make a colour material from pixels or from a file")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const std::vector<uint8_t> bytes(2 * 2 * 4, 255);

    const size_t texturesBefore = assets.textureCount();
    const MaterialHandle fromPixels = assets.createMaterial(2, 2, bytes.data(), "pixels", TextureOptions{});
    CHECK(fromPixels.valid());
    CHECK(assets.findMaterial("pixels") == fromPixels);
    CHECK(assets.textureCount() == texturesBefore + 1);
    CHECK(assets.material(fromPixels).description().baseColorTexture.valid());
    CHECK(assets.material(fromPixels).description().roughness == 1.0f); // not metallic, rough

    setLastError("");
    CHECK_FALSE(assets.createMaterial(2, 2, nullptr, "none", TextureOptions{}).valid());
    CHECK_FALSE(std::string(lastError()).empty());

    const MaterialHandle fromFile = assets.loadMaterial(checkerImage, "file", TextureOptions{});
    CHECK(fromFile.valid());
    setLastError("");
    CHECK_FALSE(assets.loadMaterial("/definitely/not/here.png", "gone", TextureOptions{}).valid());
    CHECK_FALSE(std::string(lastError()).empty());
}

TEST_CASE("a material description is checked: textures must belong to these assets")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);

    MaterialDesc broken;
    broken.occlusionTexture = TextureHandle{4242};
    setLastError("");
    CHECK_FALSE(assets.createMaterial(broken, "broken").valid());
    CHECK(std::string(lastError()).find("occlusion") != std::string::npos);
    CHECK_FALSE(assets.findMaterial("broken").valid());

    MaterialDesc fine;
    fine.metallic = 0.5f;
    const MaterialHandle handle = assets.createMaterial(fine, nullptr); // no name
    CHECK(handle.valid());
    CHECK(assets.material(handle).description().metallic == 0.5f);
}

TEST_CASE("model parts are reported with their names and checked against their range")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const ModelHandle model = assets.loadModel(sampleModel);
    REQUIRE(model.valid());
    const size_t count = assets.modelPartCount(model);
    REQUIRE(count == 2);

    const ModelPart first = assets.modelPart(model, 0);
    CHECK(std::string(first.name).size() > 0);
    CHECK(first.mesh.valid());
    CHECK(first.material.valid());

    setLastError("");
    const ModelPart beyond = assets.modelPart(model, count);
    CHECK_FALSE(beyond.mesh.valid());
    CHECK_FALSE(std::string(lastError()).empty());

    CHECK(assets.modelPartCount(ModelHandle{77}) == 0);
    CHECK_THROWS_AS(static_cast<void>(assets.model(ModelHandle{})), std::out_of_range);
}

TEST_CASE("loading a model that is not there or not valid reports it and creates nothing")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const size_t meshes = assets.meshCount();

    setLastError("");
    CHECK_FALSE(assets.loadModel("/definitely/not/here.gltf").valid());
    CHECK_FALSE(std::string(lastError()).empty());

    const auto broken = writeTempFile("lens_assets_broken.gltf", "{ this is not glTF");
    CHECK_FALSE(assets.loadModel(broken.string().c_str()).valid());
    std::filesystem::remove(broken);
    CHECK(assets.meshCount() == meshes);
}

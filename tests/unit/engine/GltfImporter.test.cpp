// Tests of GltfImporter.
#include <doctest/doctest.h>

#include "engine/EngineImpl.hpp"
#include "platform/ImageIO.hpp"
#include "rhi/null/NullDevice.hpp"
#include "TestResources.hpp"
#include "engine/GltfImporter.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    std::string base64(const std::vector<uint8_t>& bytes)
    {
        static const char* const alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string out;
        for (size_t i = 0; i < bytes.size(); i += 3) {
            const uint32_t chunk = (static_cast<uint32_t>(bytes[i]) << 16) |
                                   (i + 1 < bytes.size() ? static_cast<uint32_t>(bytes[i + 1]) << 8 : 0u) |
                                   (i + 2 < bytes.size() ? static_cast<uint32_t>(bytes[i + 2]) : 0u);
            out += alphabet[(chunk >> 18) & 63];
            out += alphabet[(chunk >> 12) & 63];
            out += i + 1 < bytes.size() ? alphabet[(chunk >> 6) & 63] : '=';
            out += i + 2 < bytes.size() ? alphabet[chunk & 63] : '=';
        }
        return out;
    }

    // A glTF file in a folder of its own: one triangle (with tangents, if asked) and one material that uses every feature, with two
    // images: `picture.png` serves as base colour and as metallic-roughness (two colour spaces), `bumps.png` as the normal map.
    std::filesystem::path writePbrModel(bool withTangents)
    {
        const std::filesystem::path directory = std::filesystem::temp_directory_path() / (withTangents ? "lens_pbr_tangents" : "lens_pbr");
        std::filesystem::create_directories(directory);
        savePng(directory / "picture.png", ImageData{2, 2, std::vector<uint8_t>(16, 255)});
        savePng(directory / "bumps.png", ImageData{2, 2, std::vector<uint8_t>(16, 128)});

        std::vector<uint8_t> bytes;
        const auto addFloats = [&](std::initializer_list<float> values) {
            for (const float value : values) {
                uint8_t raw[4];
                std::memcpy(raw, &value, 4);
                bytes.insert(bytes.end(), raw, raw + 4);
            }
        };
        addFloats({0, 0, 0, 1, 0, 0, 0, 1, 0});       // positions: 36 bytes
        addFloats({0, 0, 1, 0, 0, 1, 0, 0, 1});       // normals: 36 bytes, from 36
        addFloats({0, 1, 1, 1, 0, 0});                // uvs: 24 bytes, from 72
        addFloats({0, 0, 1, -1, 0, 0, 1, -1, 0, 0, 1, -1}); // tangents: 48 bytes, from 96 (deliberately not what would be worked out)
        const std::string attributes = withTangents ? R"(, "TANGENT": 3)" : "";
        std::ofstream(directory / "model.gltf") << R"({
  "asset": {"version": "2.0"},
  "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}],
  "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2)" << attributes << R"(}, "material": 0}]}],
  "materials": [{
    "pbrMetallicRoughness": {
      "baseColorFactor": [0.5, 0.25, 0.125, 0.75], "metallicFactor": 0.8, "roughnessFactor": 0.3,
      "baseColorTexture": {"index": 0}, "metallicRoughnessTexture": {"index": 0}},
    "normalTexture": {"index": 1, "scale": 0.7}, "occlusionTexture": {"index": 0, "strength": 0.6},
    "emissiveFactor": [1.0, 0.5, 0.0], "emissiveTexture": {"index": 0},
    "alphaMode": "MASK", "alphaCutoff": 0.4, "doubleSided": true,
    "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": 2.0}}}],
  "extensionsUsed": ["KHR_materials_emissive_strength"],
  "textures": [{"source": 0}, {"source": 1}],
  "images": [{"uri": "picture.png"}, {"uri": "bumps.png"}],
  "buffers": [{"byteLength": )" << bytes.size() << R"(, "uri": "data:application/octet-stream;base64,)" << base64(bytes) << R"("}],
  "bufferViews": [
    {"buffer": 0, "byteOffset": 0, "byteLength": 36}, {"buffer": 0, "byteOffset": 36, "byteLength": 36},
    {"buffer": 0, "byteOffset": 72, "byteLength": 24}, {"buffer": 0, "byteOffset": 96, "byteLength": 48}],
  "accessors": [
    {"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3", "min": [0, 0, 0], "max": [1, 1, 0]},
    {"bufferView": 1, "componentType": 5126, "count": 3, "type": "VEC3"},
    {"bufferView": 2, "componentType": 5126, "count": 3, "type": "VEC2"},
    {"bufferView": 3, "componentType": 5126, "count": 3, "type": "VEC4"}]
})";
        return directory / "model.gltf";
    }

} // namespace

TEST_CASE("importing a glTF model creates the meshes, materials and textures it needs, once")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const size_t meshesBefore = assets.meshCount();
    const size_t materialsBefore = assets.materialCount();
    const Rhi::Null::NullStats before = device.stats();

    const ModelHandle handle = assets.loadModel(sampleModel);
    REQUIRE(handle.valid());
    CHECK(assets.model(handle).parts.size() == 2);
    CHECK(assets.meshCount() == meshesBefore + 2);
    CHECK(assets.materialCount() == materialsBefore + 2); // a textured and a plain one
    CHECK(device.stats().textures == before.textures + 1); // the crate; the plain material uses the stand-ins the assets already have
    CHECK(device.stats().buffers == before.buffers + 4 + 2); // each mesh: vertex and index buffer; each material: its numbers
    // The sample file asks for a nearest sampler without mip levels, so its 64x64 crate texture has 1 level, not 7.
    CHECK(device.stats().textureMipLevels == before.textureMipLevels + 1);

    // Placing the model many times uploads nothing more.
    ScriptRegistryImpl registry;
    SceneImpl scene(assets, registry);
    const size_t buffers = device.stats().buffers;
    std::vector<Entity> parts(2);
    for (int i = 0; i < 5; ++i) {
        Transform root;
        root.position = {static_cast<float>(i), 0.0f, 0.0f};
        CHECK(scene.instantiate(handle, root, parts.data(), parts.size()) == 2);
    }
    CHECK(scene.entityCount() == 10);
    CHECK(device.stats().buffers == buffers);
}

TEST_CASE("the importer keeps everything a glTF material says")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const size_t texturesBefore = assets.textureCount();
    const size_t materialsBefore = assets.materialCount();

    const ModelHandle handle = assets.loadModel(writePbrModel(false).string().c_str());
    REQUIRE(handle.valid());
    REQUIRE(assets.model(handle).parts.size() == 1);
    CHECK(assets.materialCount() == materialsBefore + 1);
    // picture.png is read as colour (base colour, emissive) and as data (metallic-roughness, occlusion): two uploads; bumps.png once.
    CHECK(assets.textureCount() == texturesBefore + 3);

    const MaterialDesc& desc = assets.material(assets.model(handle).parts[0].material).description();
    CHECK(desc.baseColor.r == 0.5f);
    CHECK(desc.baseColor.g == 0.25f);
    CHECK(desc.baseColor.b == 0.125f);
    CHECK(desc.baseColor.a == 0.75f);
    CHECK(desc.metallic == doctest::Approx(0.8f));
    CHECK(desc.roughness == doctest::Approx(0.3f));
    CHECK(desc.normalScale == doctest::Approx(0.7f));
    CHECK(desc.occlusionStrength == doctest::Approx(0.6f));
    CHECK(desc.emissive.r == doctest::Approx(2.0f)); // the factor times the extension's strength
    CHECK(desc.emissive.g == doctest::Approx(1.0f));
    CHECK(desc.emissive.b == 0.0f);
    CHECK(desc.alphaMode == AlphaMode::Mask);
    CHECK(desc.alphaCutoff == doctest::Approx(0.4f));
    CHECK(desc.doubleSided);
    CHECK(desc.baseColorTexture.valid());
    CHECK(desc.metallicRoughnessTexture.valid());
    CHECK(desc.baseColorTexture != desc.metallicRoughnessTexture); // the same picture, read in two colour spaces
    CHECK(desc.normalTexture.valid());
    CHECK(desc.emissiveTexture == desc.baseColorTexture);          // shared, not uploaded again
    CHECK(desc.occlusionTexture == desc.metallicRoughnessTexture);

    // The same file with tangents loads too (the file's tangents are used as they are).
    const ModelHandle withTangents = assets.loadModel(writePbrModel(true).string().c_str());
    CHECK(withTangents.valid());
}

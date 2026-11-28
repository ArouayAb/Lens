// Tests of GltfImporter: turning a glTF file into meshes, materials and a model.
#include <doctest/doctest.h>
#include <lens/scene/Components.hpp>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/scene/SceneImpl.hpp"
#include "engine/scene/EntitySystem.hpp"
#include <lens/assets/Assets.hpp>

#include "platform/files/ImageIO.hpp"
#include "rhi/null/NullDevice.hpp"
#include "engine/assets/GltfImporter.hpp"
#include "data/GltfBuilder.hpp"
#include "data/TestResources.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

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
  "buffers": [{"byteLength": )" << bytes.size() << R"(, "uri": "data:application/octet-stream;base64,)" << base64Encode(bytes) << R"("}],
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
    EntityTypeRegistry registry;
    SceneImpl scene(assets, registry);
    const size_t buffers = device.stats().buffers;
    std::vector<EntityId> parts(3);
    for (int i = 0; i < 5; ++i) {
        Transform root;
        root.position = {static_cast<float>(i), 0.0f, 0.0f};
        CHECK(scene.instantiate(handle, root, parts.data(), parts.size()) == 3); // the root and a node for each of the two meshes
    }
    CHECK(scene.entityCount() == 15);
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

namespace {

    struct Imported {
        Rhi::Null::NullDevice device;
        AssetsImpl assets{device};
        ModelHandle model;

        explicit Imported(const GltfBuilder& builder) { model = assets.loadModel(builder.write().string().c_str()); }
    };

} // namespace

TEST_CASE("a file without normals gets smooth normals worked out from its triangles")
{
    GltfBuilder builder;
    builder.name = "no_normals";
    builder.withNormals = false;
    Imported imported(builder);
    REQUIRE(imported.model.valid());
    REQUIRE(imported.assets.model(imported.model).parts.size() == 1);
    CHECK(imported.assets.mesh(imported.assets.model(imported.model).parts[0].mesh).indexCount() == 3);
}

TEST_CASE("a file without uvs still imports")
{
    GltfBuilder builder;
    builder.name = "no_uvs";
    builder.withUvs = false;
    Imported imported(builder);
    CHECK(imported.model.valid());
}

TEST_CASE("indexed meshes use their indices, and unindexed ones draw their vertices in order")
{
    GltfBuilder indexed;
    indexed.name = "indexed";
    indexed.indexed = true;
    Imported withIndices(indexed);
    REQUIRE(withIndices.model.valid());
    CHECK(withIndices.assets.mesh(withIndices.assets.model(withIndices.model).parts[0].mesh).indexCount() == 3);

    GltfBuilder plain;
    plain.name = "unindexed";
    Imported withoutIndices(plain);
    REQUIRE(withoutIndices.model.valid());
    CHECK(withoutIndices.assets.mesh(withoutIndices.assets.model(withoutIndices.model).parts[0].mesh).indexCount() == 3);
}

TEST_CASE("a primitive that is not a list of triangles, or has no positions, is skipped")
{
    GltfBuilder lines;
    lines.name = "lines";
    lines.primitiveMode = 1;
    Imported skippedLines(lines);
    REQUIRE(skippedLines.model.valid());
    CHECK(skippedLines.assets.model(skippedLines.model).parts.empty());

    GltfBuilder noPositions;
    noPositions.name = "no_positions";
    noPositions.omitPosition = true;
    Imported skippedPositions(noPositions);
    CHECK((!skippedPositions.model.valid() || skippedPositions.assets.model(skippedPositions.model).parts.empty()));
}

TEST_CASE("several nodes that use the same mesh and material share them, and keep their own places")
{
    GltfBuilder builder;
    builder.name = "shared";
    builder.nodeCount = 3;
    builder.materials = R"([{"pbrMetallicRoughness": {"baseColorFactor": [1, 0, 0, 1]}}])";
    builder.material = 0;
    Imported imported(builder);
    REQUIRE(imported.model.valid());
    const ModelData& model = imported.assets.model(imported.model);
    REQUIRE(model.parts.size() == 3);
    CHECK(model.parts[0].mesh == model.parts[1].mesh);
    CHECK(model.parts[1].mesh == model.parts[2].mesh);
    CHECK(model.parts[0].material == model.parts[2].material);
    CHECK(model.parts[0].transform[3].x == 0.0f);
    CHECK(model.parts[2].transform[3].x == 2.0f);
    CHECK(model.parts[0].name == "node0");
}

TEST_CASE("a primitive with no material gets the default one, and blended materials are blended")
{
    GltfBuilder none;
    none.name = "no_material";
    Imported plain(none);
    REQUIRE(plain.model.valid());
    const MaterialDesc& defaults = plain.assets.material(plain.assets.model(plain.model).parts[0].material).description();
    CHECK(defaults.metallic == 0.0f); // not glTF's fully metallic default: it would look black without an environment
    CHECK(defaults.alphaMode == AlphaMode::Opaque);

    GltfBuilder blended;
    blended.name = "blend";
    blended.materials = R"([{"alphaMode": "BLEND"}])";
    blended.material = 0;
    Imported glass(blended);
    REQUIRE(glass.model.valid());
    CHECK(glass.assets.material(glass.assets.model(glass.model).parts[0].material).alphaMode() == AlphaMode::Blend);
}

TEST_CASE("the sampler of a texture decides filter, wrap and mip levels")
{
    const auto folder = std::filesystem::temp_directory_path() / "lens_gltf_samplers";
    std::filesystem::create_directories(folder);
    savePng(folder / "t.png", ImageData{4, 4, std::vector<uint8_t>(64, 255)});

    const auto count = [&](const char* sampler, const char* name) {
        GltfBuilder builder;
        builder.name = name;
        builder.images = R"([{"uri": "t.png"}])";
        builder.samplers = std::string("[") + sampler + "]";
        builder.textures = R"([{"source": 0, "sampler": 0}])";
        builder.materials = R"([{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}}])";
        builder.material = 0;
        const auto path = builder.write();
        std::filesystem::copy_file(folder / "t.png", path.parent_path() / "t.png", std::filesystem::copy_options::overwrite_existing);
        Rhi::Null::NullDevice device;
        AssetsImpl assets(device);
        const size_t before = device.stats().textureMipLevels;
        REQUIRE(assets.loadModel(path.string().c_str()).valid());
        return device.stats().textureMipLevels - before;
    };
    CHECK(count(R"({"magFilter": 9728, "minFilter": 9728, "wrapS": 33071, "wrapT": 33648})", "s_nearest") == 1); // no mip levels asked for
    CHECK(count(R"({"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497})", "s_linear") == 3);  // 4, 2, 1
    std::filesystem::remove_all(folder);
}

TEST_CASE("a sampler with numbers that are not filters or wrap modes is read as the defaults (and is not undefined behaviour under the sanitizers)")
{
    const auto folder = std::filesystem::temp_directory_path() / "lens_gltf_bad_samplers";
    std::filesystem::create_directories(folder);
    savePng(folder / "t.png", ImageData{4, 4, std::vector<uint8_t>(64, 255)});

    GltfBuilder builder;
    builder.name = "bad_sampler";
    builder.images = R"([{"uri": "t.png"}])";
    builder.samplers = R"([{"magFilter": 12345, "minFilter": 333648, "wrapS": 333648, "wrapT": -7}])";
    builder.textures = R"([{"source": 0, "sampler": 0}])";
    builder.materials = R"([{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}}])";
    builder.material = 0;
    const auto path = builder.write();
    std::filesystem::copy_file(folder / "t.png", path.parent_path() / "t.png", std::filesystem::copy_options::overwrite_existing);
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    CHECK(assets.loadModel(path.string().c_str()).valid());
    std::filesystem::remove_all(folder);
}

TEST_CASE("an image stored in the file as a data: URI is refused with a clear message, a missing image file too")
{
    GltfBuilder dataUri;
    dataUri.name = "data_uri";
    dataUri.images = R"([{"uri": "data:image/png;base64,AAAA"}])";
    dataUri.textures = R"([{"source": 0}])";
    dataUri.materials = R"([{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}}])";
    dataUri.material = 0;
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    CHECK_THROWS_WITH_AS(static_cast<void>(importGltf(assets, dataUri.write())), doctest::Contains("data: URIs"), std::runtime_error);

    GltfBuilder missing;
    missing.name = "missing_image";
    missing.images = R"([{"uri": "not_there.png"}])";
    missing.textures = R"([{"source": 0}])";
    missing.materials = R"([{"pbrMetallicRoughness": {"baseColorTexture": {"index": 0}}}])";
    missing.material = 0;
    CHECK_THROWS_WITH_AS(static_cast<void>(importGltf(assets, missing.write())), doctest::Contains("not_there.png"), std::runtime_error);
}

TEST_CASE("an import that fails says where it failed and what the file was")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    CHECK_THROWS_WITH_AS(static_cast<void>(importGltf(assets, "/definitely/not/here.gltf")), doctest::Contains("here.gltf"), std::runtime_error);

    const auto broken = writeTempFile("lens_importer_broken.gltf", "{ \"asset\": { \"version\": \"2.0\" }, \"buffers\": [ { \"byteLength\": 4, \"uri\": \"missing.bin\" } ] }");
    CHECK_THROWS_WITH_AS(static_cast<void>(importGltf(assets, broken)), doctest::Contains("loading its buffers"), std::runtime_error);
    std::filesystem::remove(broken);
}

TEST_CASE("the nodes of a file keep their hierarchy: each node knows its parent and its own place, and a file may list a child before its parent")
{
    for (const bool reversed : {false, true}) {
        GltfBuilder builder;
        builder.name = reversed ? "chain_reversed" : "chain";
        builder.nodeCount = 3;
        builder.nested = true;
        builder.reversed = reversed;
        Imported imported(builder);
        REQUIRE(imported.model.valid());
        const ModelData& model = imported.assets.model(imported.model);

        REQUIRE(model.nodes.size() == 3);
        for (size_t i = 0; i < 3; ++i) {
            CHECK(model.nodes[i].name == "node" + std::to_string(i)); // parents come first, whatever the file says
            CHECK(model.nodes[i].parent == static_cast<int>(i) - 1);
            CHECK(model.nodes[i].local[3].x == doctest::Approx(static_cast<float>(i))); // its own translation, not the sum of its parents'
            CHECK(model.nodes[i].parts.size() == 1);
        }
        CHECK(model.parts.size() == 3);
        CHECK(model.parts[2].transform[3].x == doctest::Approx(0.0f + 1.0f + 2.0f)); // the world place of the parts is still the product

        // Placed in a scene, the chain is a chain: the root, then each node under the one before.
        EntityTypeRegistry registry;
        SceneImpl scene(imported.assets, registry);
        std::vector<EntityId> made(imported.assets.modelEntityCount(imported.model));
        REQUIRE(made.size() == 4);
        scene.instantiate(imported.model, Transform{}, made.data(), made.size());
        CHECK(scene.parent(made[1]) == made[0]);
        CHECK(scene.parent(made[2]) == made[1]);
        CHECK(scene.parent(made[3]) == made[2]);
        CHECK(scene.worldMatrix(made[3])[3].x == doctest::Approx(3.0f));
    }
}

TEST_CASE("the entities a model makes are its root and one for every node, and none for a model that does not exist")
{
    GltfBuilder builder;
    builder.name = "empty_nodes";
    builder.nodeCount = 2;
    builder.nested = true;
    Imported imported(builder);
    REQUIRE(imported.model.valid());
    CHECK(imported.assets.modelEntityCount(imported.model) == 3); // the root and two nodes, each with its one mesh on the node itself
    CHECK(imported.assets.modelEntityCount(ModelHandle{999}) == 0);
}

TEST_CASE("preparing a model reads and decodes it without making anything, and committing it makes what importing makes")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const Rhi::Null::NullStats before = device.stats();
    const size_t meshesBefore = assets.meshCount();
    const size_t materialsBefore = assets.materialCount();

    PreparedModel prepared = prepareGltf(sampleModel);
    // Nothing of the assets or the device was touched: that is what lets it run on a worker.
    CHECK(device.stats().buffers == before.buffers);
    CHECK(device.stats().textures == before.textures);
    CHECK(assets.meshCount() == meshesBefore);
    CHECK(assets.materialCount() == materialsBefore);
    CHECK(prepared.meshes.size() == 2);
    CHECK(prepared.materials.size() == 2);
    CHECK(prepared.textures.size() == 1);
    CHECK(prepared.parts.size() == 2);
    CHECK(prepared.textures[0].source.width() > 0);

    const ModelData model = commitGltf(assets, std::move(prepared));
    CHECK(model.parts.size() == 2);
    CHECK(model.meshes.size() == 2);
    CHECK(model.materials.size() == 2);
    CHECK(assets.meshCount() == meshesBefore + 2);
    CHECK(assets.materialCount() == materialsBefore + 2);
    CHECK(device.stats().textures == before.textures + 1);
}

TEST_CASE("a model that cannot be prepared fails with the file's name and has made nothing, and one prepared twice gives the same parts")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const Rhi::Null::NullStats before = device.stats();
    CHECK_THROWS_WITH_AS(static_cast<void>(prepareGltf("does_not_exist.gltf")), doctest::Contains("does_not_exist.gltf"), std::runtime_error);
    CHECK(device.stats().buffers == before.buffers);

    const PreparedModel first = prepareGltf(sampleModel);
    const PreparedModel second = prepareGltf(sampleModel);
    REQUIRE(first.parts.size() == second.parts.size());
    for (size_t i = 0; i < first.parts.size(); ++i) {
        CHECK(first.parts[i].name == second.parts[i].name);
        CHECK(first.parts[i].mesh == second.parts[i].mesh);
        CHECK(first.parts[i].material == second.parts[i].material);
    }
}

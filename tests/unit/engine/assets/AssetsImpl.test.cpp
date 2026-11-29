// Tests of AssetsImpl: owns the meshes, materials and models.
#include <doctest/doctest.h>

#include <string>
#include <vector>
#include <lens/Api.hpp>
#include "engine/assets/AssetsImpl.hpp"
#include "util/diagnostics/Errors.hpp"
#include "data/TestResources.hpp"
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

// --- How long assets live --------------------------------------------------------------------------------------

namespace {

    const std::string checkerFile = std::string(LENS_RESOURCE_DIR) + "/models/checker.png";
    const std::string sampleModelFile = std::string(LENS_RESOURCE_DIR) + "/models/sample.gltf";

} // namespace

TEST_CASE("a released mesh is gone for its handle, and the memory it used is not counted any more")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const size_t meshesBefore = assets.meshCount();
    const uint64_t bytesBefore = assets.meshBytes();

    const MeshHandle mesh = assets.addMesh(triangle(), "triangle");
    CHECK(assets.meshCount() == meshesBefore + 1);
    CHECK(assets.release(mesh));

    CHECK(assets.meshCount() == meshesBefore);
    CHECK(assets.meshBytes() == bytesBefore);
    CHECK(assets.tryMesh(mesh) == nullptr);
    CHECK_THROWS_AS(static_cast<void>(assets.mesh(mesh)), std::out_of_range);
    CHECK_FALSE(assets.findMesh("triangle").valid());
}

TEST_CASE("releasing a handle that finds nothing, or twice, is reported")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const MeshHandle mesh = assets.addMesh(triangle(), "triangle");

    CHECK(assets.release(mesh));
    CHECK_FALSE(assets.release(mesh));
    CHECK(std::string(lastError()).find("released already") != std::string::npos);
    CHECK_FALSE(assets.release(MeshHandle{}));
    CHECK_FALSE(assets.release(TextureHandle{99, 1}));
}

TEST_CASE("the handle of a released asset is not taken for the asset that uses its slot")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const MeshHandle first = assets.addMesh(triangle());
    CHECK(assets.release(first));
    const MeshHandle second = assets.addMesh(triangle());

    CHECK(second.index == first.index); // the slot is used again
    CHECK(assets.tryMesh(first) == nullptr);
    CHECK(assets.tryMesh(second) != nullptr);
}

TEST_CASE("the assets every engine has cannot be released")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    CHECK_FALSE(assets.release(assets.cube()));
    CHECK(std::string(lastError()).find("built in") != std::string::npos);
    CHECK_FALSE(assets.release(assets.whiteMaterial()));
    CHECK_FALSE(assets.release(assets.checkerMaterial()));
    CHECK_FALSE(assets.release(assets.findTexture("")));           // a texture that was never named is not a way in
    CHECK_FALSE(assets.release(TextureHandle{0, 1}));              // the stand-in textures
    CHECK_FALSE(assets.release(TextureHandle{3, 1}));              // the picture of the checker material
    CHECK(assets.tryMesh(assets.cube()) != nullptr);
}

TEST_CASE("a name can be used by one asset at a time, and again once it is released")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const MeshHandle first = assets.addMesh(triangle(), "shape");

    CHECK_THROWS_WITH_AS(static_cast<void>(assets.addMesh(triangle(), "shape")), doctest::Contains("already a mesh named 'shape'"), std::invalid_argument);
    CHECK(assets.findMesh("shape") == first);

    CHECK(assets.release(first));
    const MeshHandle again = assets.addMesh(triangle(), "shape");
    CHECK(assets.findMesh("shape") == again);
}

TEST_CASE("a released asset is destroyed when the frames that may use it are over, not before")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const MeshHandle mesh = assets.addMesh(triangle());
    const uint64_t memoryWithMesh = device.memoryUsage().used;

    assets.frameFinished(10, 2);
    CHECK(assets.release(mesh));
    CHECK(assets.retiredCount() == 1);
    CHECK(device.memoryUsage().used == memoryWithMesh); // still on the GPU

    assets.frameFinished(11, 2);
    assets.frameFinished(12, 2);
    CHECK(assets.retiredCount() == 1); // frame 10 may still be drawing
    assets.frameFinished(13, 2);
    CHECK(assets.retiredCount() == 0);
    CHECK(device.memoryUsage().used < memoryWithMesh); // gone
}

TEST_CASE("loading the same file again gives the same texture, and every load needs its release")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const size_t texturesBefore = assets.textureCount();

    const TextureHandle first = assets.textureFromFile(checkerFile, ColorSpace::Srgb, {}, TextureOptions{});
    const TextureHandle second = assets.textureFromFile(checkerFile, ColorSpace::Srgb, {}, TextureOptions{});
    CHECK(second == first);
    CHECK(assets.textureCount() == texturesBefore + 1);

    CHECK(assets.release(first));
    CHECK(assets.textureCount() == texturesBefore + 1); // one reference is left
    CHECK(assets.release(second));
    CHECK(assets.textureCount() == texturesBefore);
}

TEST_CASE("the same file read as colour and as data, or with other options, is a different texture")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const TextureHandle colour = assets.textureFromFile(checkerFile, ColorSpace::Srgb, {}, TextureOptions{});
    const TextureHandle data = assets.textureFromFile(checkerFile, ColorSpace::Linear, {}, TextureOptions{});
    TextureOptions nearest;
    nearest.filter = TextureFilter::Nearest;
    const TextureHandle pixelated = assets.textureFromFile(checkerFile, ColorSpace::Srgb, {}, nearest);

    CHECK(colour != data);
    CHECK(colour != pixelated);
}

TEST_CASE("a material keeps its textures alive until the material is released")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const TextureHandle picture = assets.addTexture(ImageData{4, 4, std::vector<uint8_t>(64, 200)}, ColorSpace::Srgb, "bricks");
    MaterialDesc desc;
    desc.baseColorTexture = picture;
    desc.emissiveTexture = picture; // a texture can fill two slots
    const MaterialHandle material = assets.addMaterial(desc, "wall");

    CHECK(assets.release(picture)); // mine; the material has its own
    CHECK_NOTHROW(static_cast<void>(assets.texture(picture)));

    CHECK(assets.release(material));
    CHECK_THROWS_AS(static_cast<void>(assets.texture(picture)), std::out_of_range); // nothing keeps it now
}

TEST_CASE("a material made from a file shares the texture of every other load of that file")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const size_t texturesBefore = assets.textureCount();

    const TextureHandle texture = assets.textureFromFile(checkerFile, ColorSpace::Srgb, {}, TextureOptions{});
    const MaterialHandle material = assets.materialFromFile(checkerFile, "floor", TextureOptions{});
    CHECK(assets.textureCount() == texturesBefore + 1); // the material did not load the picture again
    CHECK(assets.materialFromFile(checkerFile, "other name", TextureOptions{}) == material);

    CHECK(assets.release(material));
    CHECK(assets.release(material)); // the second load's reference
    CHECK(assets.release(texture));
    CHECK(assets.textureCount() == texturesBefore);
}

TEST_CASE("a model owns the meshes and materials it made, and gives them back when it is released")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const size_t meshes = assets.meshCount();
    const size_t materials = assets.materialCount();
    const size_t textures = assets.textureCount();

    const ModelHandle model = assets.modelFromFile(sampleModelFile);
    REQUIRE(assets.model(model).parts.size() > 0);
    CHECK(assets.meshCount() > meshes);
    CHECK(assets.modelFromFile(sampleModelFile) == model); // loaded once

    const MeshHandle partMesh = assets.model(model).parts[0].mesh;
    CHECK(assets.release(model));
    CHECK(assets.tryMesh(partMesh) != nullptr); // the second load still holds the model
    CHECK(assets.release(model));
    CHECK(assets.tryMesh(partMesh) == nullptr);
    CHECK(assets.meshCount() == meshes);
    CHECK(assets.materialCount() == materials);
    CHECK(assets.textureCount() == textures);
    CHECK_THROWS_AS(static_cast<void>(assets.model(model)), std::out_of_range);
}

TEST_CASE("a material that names a released texture is refused")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const TextureHandle picture = assets.addTexture(ImageData{1, 1, {255, 255, 255, 255}}, ColorSpace::Srgb);
    CHECK(assets.release(picture));

    MaterialDesc desc;
    desc.baseColorTexture = picture;
    CHECK_THROWS_WITH_AS(static_cast<void>(assets.addMaterial(desc)), doctest::Contains("released"), std::invalid_argument);
}

TEST_CASE("a material or a mesh that was released is not found by the renderer's lookups, which fall back instead of throwing")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const MaterialHandle material = assets.addMaterial(MaterialDesc{}, "plain");
    CHECK(assets.release(material));

    CHECK(&assets.materialOrDefault(material) == &assets.material(assets.defaultMaterial()));
    CHECK(&assets.materialOrDefault(MaterialHandle{}) == &assets.material(assets.defaultMaterial()));
}

// --- Fonts ---------------------------------------------------------------------------------------------------

TEST_CASE("a font is loaded from a file, found by name, shared by loads of the same file, and gone when every reference is released")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const std::string file = std::string(LENS_RESOURCE_DIR) + "/fonts/RobotoMono-Regular.ttf";

    const FontHandle first = assets.loadFont(file.c_str(), "mono");
    REQUIRE(first.valid());
    CHECK(assets.fontCount() == 1);
    CHECK(assets.findFont("mono") == first);
    CHECK_FALSE(assets.findFont("other").valid());
    CHECK(assets.fontOrDefault(first) != FontFace::builtIn()); // the loaded font, not the engine's

    const FontHandle again = assets.loadFont(file.c_str(), nullptr); // the same file: the same font, one more reference
    CHECK(again == first);
    CHECK(assets.fontCount() == 1);

    CHECK(assets.release(first));
    CHECK(assets.fontOrDefault(first) != FontFace::builtIn()); // one reference is left
    CHECK(assets.release(first));
    CHECK(assets.fontCount() == 0);
    CHECK(assets.fontOrDefault(first) == FontFace::builtIn()); // gone: the engine's font
    CHECK_FALSE(assets.findFont("mono").valid());
    setLastError("");
    CHECK_FALSE(assets.release(first)); // a third time is reported
    CHECK_FALSE(std::string(lastError()).empty());
}

TEST_CASE("a font that is not there or is not a font is reported, a name is used once, and the engine's font needs no handle")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    setLastError("");
    CHECK_FALSE(assets.loadFont("/definitely/not/here.ttf").valid());
    CHECK_FALSE(std::string(lastError()).empty());

    const auto junk = writeTempFile("lens_assets_junk.ttf", std::string(200, 'x'));
    setLastError("");
    CHECK_FALSE(assets.loadFont(junk.string().c_str()).valid());
    CHECK(std::string(lastError()).find("could not be read") != std::string::npos);
    std::filesystem::remove(junk);
    CHECK_FALSE(assets.loadFont(nullptr).valid());
    CHECK(assets.fontCount() == 0);

    CHECK(assets.fontOrDefault(FontHandle{}) == FontFace::builtIn());

    const std::string file = std::string(LENS_RESOURCE_DIR) + "/fonts/RobotoMono-Regular.ttf";
    REQUIRE(assets.loadFont(file.c_str(), "taken").valid());
    const auto copy = std::filesystem::temp_directory_path() / "lens_assets_copy.ttf";
    std::filesystem::copy_file(file, copy, std::filesystem::copy_options::overwrite_existing);
    setLastError("");
    CHECK_FALSE(assets.loadFont(copy.string().c_str(), "taken").valid()); // another file, the same name
    CHECK(std::string(lastError()).find("taken") != std::string::npos);
    std::filesystem::remove(copy);
}

TEST_CASE("the baked sizes of the fonts are kept between frames, and dropped when they pile up and are not used")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    for (int height = 10; height < 10 + static_cast<int>(FontBank::keepAtMost) + 4; ++height) assets.fontBank().font(FontFace::builtIn(), height);
    CHECK(assets.fontBank().size() == FontBank::keepAtMost + 4);
    assets.frameFinished(1, 2); // a frame is over: those used in it stay...
    assets.frameFinished(2, 2); // ...and a frame in which they were not used lets the extra ones go
    CHECK(assets.fontBank().size() == FontBank::keepAtMost);
}

TEST_CASE("sounds are loaded from files and made from samples, shared by file, found by name, and released")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const std::string file = (std::filesystem::path(LENS_RESOURCE_DIR) / "sounds" / "click.ogg").string();

    const SoundHandle click = assets.loadSound(file.c_str(), "click");
    REQUIRE(click.valid());
    CHECK(assets.findSound("click") == click);
    CHECK(assets.soundCount() == 1);
    CHECK(assets.soundDuration(click) > 0.0f);
    CHECK_FALSE(assets.sound(click).streamed());

    CHECK(assets.loadSound(file.c_str()) == click); // the same file, in the same way: the same sound, one more reference
    CHECK(assets.soundCount() == 1);
    const SoundHandle streamed = assets.loadSound(file.c_str(), SoundOptions{.stream = true});
    CHECK(streamed != click);
    CHECK(assets.sound(streamed).streamed());
    CHECK(assets.soundDuration(streamed) == doctest::Approx(assets.soundDuration(click)).epsilon(0.01));

    const std::vector<float> samples(4800, 0.5f);
    const SoundHandle beep = assets.createSound(1, 48000, samples.data(), samples.size(), "beep");
    REQUIRE(beep.valid());
    CHECK(assets.soundDuration(beep) == doctest::Approx(0.1f));
    setLastError("");
    CHECK_FALSE(assets.createSound(1, 48000, samples.data(), samples.size(), "beep").valid()); // the name is taken
    CHECK(std::string(lastError()).find("beep") != std::string::npos);
    CHECK_FALSE(assets.createSound(5, 48000, samples.data(), samples.size()).valid());
    CHECK_FALSE(assets.createSound(1, 48000, nullptr, 10).valid());

    CHECK(assets.release(click));
    CHECK(assets.release(click)); // two references
    CHECK_FALSE(assets.release(click));
    CHECK(std::string(lastError()).find("sound") != std::string::npos);
    CHECK_FALSE(assets.findSound("click").valid());
    CHECK(assets.soundDuration(click) == 0.0f);
    CHECK_THROWS_AS(static_cast<void>(assets.sound(click)), std::invalid_argument);
    CHECK(assets.release(beep));
    CHECK(assets.release(streamed));
    CHECK(assets.soundCount() == 0);
}

TEST_CASE("a sound file that cannot be loaded gives an invalid handle and an error that names it")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    setLastError("");
    CHECK_FALSE(assets.loadSound("no_such_sound.ogg").valid());
    CHECK(std::string(lastError()).find("no_such_sound.ogg") != std::string::npos);
    CHECK_FALSE(assets.loadSound(nullptr).valid());
    const auto junk = writeTempFile("lens_assets_junk.wav", std::string(300, 'x'));
    CHECK_FALSE(assets.loadSound(junk.string().c_str()).valid());
    CHECK_FALSE(assets.loadSound(junk.string().c_str(), SoundOptions{.stream = true}).valid());
    std::filesystem::remove(junk);
    CHECK(assets.soundCount() == 0);
}

TEST_CASE("a mesh with levels of detail is made only if each level is whole triangles of its vertices, coarser than the one before, with a bigger error")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    MeshData data = makeCube();
    const std::vector<uint32_t> six(data.indices.begin(), data.indices.begin() + 6);
    const std::vector<uint32_t> eighteen(data.indices.begin(), data.indices.begin() + 18);

    MeshData good = data;
    good.lods = {{eighteen, 0.02f}, {six, 0.1f}};
    const MeshHandle made = assets.addMesh(good, "levelled");
    CHECK(assets.mesh(made).levelCount() == 3);

    MeshData notTriangles = data;
    notTriangles.lods = {{std::vector<uint32_t>(data.indices.begin(), data.indices.begin() + 7), 0.02f}};
    CHECK_THROWS_AS(static_cast<void>(assets.addMesh(notTriangles, "a")), std::invalid_argument);
    MeshData empty = data;
    empty.lods = {{{}, 0.02f}};
    CHECK_THROWS_AS(static_cast<void>(assets.addMesh(empty, "b")), std::invalid_argument);
    MeshData outside = data;
    std::vector<uint32_t> past = six;
    past[0] = static_cast<uint32_t>(data.vertices.size());
    outside.lods = {{past, 0.02f}};
    CHECK_THROWS_AS(static_cast<void>(assets.addMesh(outside, "c")), std::invalid_argument);
    MeshData notCoarser = data;
    notCoarser.lods = {{data.indices, 0.02f}};
    CHECK_THROWS_AS(static_cast<void>(assets.addMesh(notCoarser, "d")), std::invalid_argument);
    MeshData errorNotBigger = data;
    errorNotBigger.lods = {{eighteen, 0.1f}, {six, 0.1f}};
    CHECK_THROWS_AS(static_cast<void>(assets.addMesh(errorNotBigger, "e")), std::invalid_argument);
    MeshData zeroError = data;
    zeroError.lods = {{six, 0.0f}};
    CHECK_THROWS_AS(static_cast<void>(assets.addMesh(zeroError, "f")), std::invalid_argument);
}

TEST_CASE("the names of the assets of a kind are listed, and a kind that is not one is refused with the choices")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    MeshData triangle;
    triangle.vertices = {{{0, 0, 0}, {0, 0, 1}, {0, 0}}, {{1, 0, 0}, {0, 0, 1}, {1, 0}}, {{0, 1, 0}, {0, 0, 1}, {0, 1}}};
    triangle.indices = {0, 1, 2};
    const MeshHandle mesh = assets.addMesh(triangle, "wedge");
    const std::vector<std::string> meshes = assets.assetNames("mesh");
    CHECK(std::find(meshes.begin(), meshes.end(), "wedge") != meshes.end());
    CHECK(assets.meshName(mesh) == "wedge");
    CHECK(assets.meshName(MeshHandle{}).empty());
    for (const char* kind : {"material", "texture", "environment", "sound", "font"}) CHECK_NOTHROW((void)assets.assetNames(kind));
    CHECK_THROWS_WITH_AS((void)assets.assetNames("sprite"), doctest::Contains("use mesh"), std::invalid_argument);
}

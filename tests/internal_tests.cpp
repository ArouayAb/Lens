// White-box tests of the library's private parts (input state, clock, image files, camera math, scripts driven with
// exact times, the renderer's calls on the null backend). They link the static copy of the internals, lens_internal.
// Tests that only use the public API are in api_tests.cpp.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <lens/core/Geometry.hpp>
#include <lens/core/Shapes.hpp>
#include <memory>
#include "engine/AssetsImpl.hpp"
#include "engine/CameraMath.hpp"
#include "engine/Renderer.hpp"
#include "engine/SceneImpl.hpp"
#include "engine/SceneLoader.hpp"
#include "engine/ScriptSystem.hpp"
#include "platform/Clock.hpp"
#include "platform/ImageIO.hpp"
#include "platform/InputImpl.hpp"
#include "rhi/null/NullDevice.hpp"
#include "rhi/vulkan/EmbeddedShaders.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    const char* const sampleModel = LENS_RESOURCE_DIR "/models/sample.gltf";

    // A device, assets, a registry with the built-in scripts and an empty scene. The scene is declared last so
    // that it is destroyed first (scripts may refer to the others).
    struct World {
        Rhi::Null::NullDevice device;
        AssetsImpl assets{device};
        ScriptRegistryImpl registry;
        InputImpl input;
        SceneImpl scene{assets, registry};

        World() { registerBuiltinScripts(registry); }
        void update(double deltaTime, double time) { updateScripts(scene, assets, input, deltaTime, time); }
        void addScript(Entity entity, const char* name, const ScriptParams& params)
        {
            scene.addScript(entity, registry.create(name, params));
        }
    };

    // Everything a renderer test needs: a null device, an offscreen target, assets, the demo scene and a renderer.
    // Members are destroyed in reverse order, so the renderer goes first and the device last.
    struct NullWorld {
        Rhi::Null::NullDevice device;
        std::unique_ptr<Rhi::OffscreenTarget> target = device.createOffscreenTarget({640, 360});
        AssetsImpl assets{device};
        ScriptRegistryImpl registry;
        SceneImpl scene{assets, registry};
        Renderer renderer{device, *target, assets};

        NullWorld()
        {
            registerBuiltinScripts(registry);
            loadSceneFile(LENS_RESOURCE_DIR "/scenes/demo.json", scene, assets, registry);
        }
    };

} // namespace

// --- Input and clock ----------------------------------------------------------------------------------------------

TEST_CASE("a key is 'pressed' only in the frame it goes down, and stays 'down' while held")
{
    InputImpl input;

    input.newFrame();
    input.keyEvent(Key::W, true);
    CHECK(input.isDown(Key::W));
    CHECK(input.wasPressed(Key::W));

    input.newFrame(); // next frame: still held, no longer a fresh press
    CHECK(input.isDown(Key::W));
    CHECK_FALSE(input.wasPressed(Key::W));

    input.keyEvent(Key::W, true); // key repeat from the operating system is not a new press
    CHECK_FALSE(input.wasPressed(Key::W));

    input.newFrame();
    input.keyEvent(Key::W, false);
    CHECK_FALSE(input.isDown(Key::W));
    CHECK(input.wasReleased(Key::W));
}

TEST_CASE("mouse movement accumulates within a frame and the first event is not a jump")
{
    InputImpl input;
    input.cursorEvent(500.0, 300.0); // the cursor was already somewhere when the window opened
    CHECK(input.mouseDelta().x == 0.0f);

    input.newFrame();
    input.cursorEvent(510.0, 300.0);
    input.cursorEvent(515.0, 290.0);
    CHECK(input.mouseDelta().x == doctest::Approx(15.0f));
    CHECK(input.mouseDelta().y == doctest::Approx(-10.0f));
    CHECK(input.mousePosition().x == doctest::Approx(515.0f));

    input.newFrame();
    CHECK(input.mouseDelta().x == 0.0f);
}

TEST_CASE("mouse buttons and scrolling")
{
    InputImpl input;
    input.newFrame();
    input.mouseButtonEvent(MouseButton::Right, true);
    input.scrollEvent(1.0);
    input.scrollEvent(0.5);
    CHECK(input.isDown(MouseButton::Right));
    CHECK(input.wasPressed(MouseButton::Right));
    CHECK_FALSE(input.isDown(MouseButton::Left));
    CHECK(input.scrollDelta() == doctest::Approx(1.5f));
}

TEST_CASE("the clock reports no time for the first tick and then increasing time")
{
    Clock clock;
    CHECK(clock.tick() == 0.0);
    const double first = clock.elapsed();
    CHECK(clock.tick() >= 0.0);
    CHECK(clock.elapsed() >= first);
}

// --- Images -------------------------------------------------------------------------------------------------------

TEST_CASE("a cube has 24 vertices, 12 triangles and unit normals")
{
    const MeshData cube = makeCube(2.0f);
    CHECK(cube.vertices.size() == 24);
    CHECK(cube.indices.size() == 36);
    for (uint32_t index : cube.indices) CHECK(index < cube.vertices.size());
    for (const Vertex& vertex : cube.vertices) {
        CHECK(length(vertex.normal) == doctest::Approx(1.0f));
        CHECK(std::abs(vertex.position.x) == doctest::Approx(1.0f));
    }
}

TEST_CASE("the checkerboard marks its top-left cell red")
{
    const ImageData image = makeCheckerboard(64, 8);
    REQUIRE(image.pixels.size() == 64u * 64u * 4u);
    CHECK(image.pixels[0] == 220);
    CHECK(image.pixels[1] == 40);
    CHECK(image.pixels[8 * 4] != 220); // 8 pixels to the right is another cell
}

TEST_CASE("images survive a round trip through a PNG file")
{
    const ImageData image = makeCheckerboard(32, 4);
    const auto path = std::filesystem::temp_directory_path() / "lens_image_roundtrip.png";

    saveImage(path, image);
    const ImageData loaded = loadImage(path);
    std::filesystem::remove(path);

    CHECK(loaded.width == 32);
    CHECK(loaded.height == 32);
    CHECK(loaded.pixels == image.pixels);
}

TEST_CASE("loading a missing image reports which file it was")
{
    CHECK_THROWS_WITH_AS(static_cast<void>(loadImage("/definitely/not/here.png")), doctest::Contains("here.png"), std::runtime_error);
}

// --- Camera -------------------------------------------------------------------------------------------------------

TEST_CASE("the camera's projection keeps proportions when the aspect ratio changes")
{
    const Camera camera;
    const Mat4 square = camera.projection(1.0f);
    const Mat4 wide = camera.projection(2.0f);

    CHECK(wide[0][0] == doctest::Approx(square[0][0] / 2.0f)); // a wider image squeezes X
    CHECK(wide[1][1] == doctest::Approx(square[1][1]));
    CHECK(square[1][1] < 0.0f); // Vulkan's clip space has Y pointing down, so the projection flips it
}

// --- Assets -------------------------------------------------------------------------------------------------------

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
    CHECK(device.stats().textures == before.textures + 2);
    CHECK(device.stats().buffers == before.buffers + 4);  // each mesh: vertex and index buffer
    // The sample file asks for a nearest sampler without mip levels, so its 64x64 crate texture has 1 level, not 7.
    CHECK(device.stats().textureMipLevels == before.textureMipLevels + 2);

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

TEST_CASE("asking for an asset that does not exist throws")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    CHECK_THROWS_AS(static_cast<void>(assets.mesh(MeshHandle{})), std::out_of_range);
    CHECK_THROWS_AS(static_cast<void>(assets.material(MaterialHandle{99})), std::out_of_range);
    CHECK_NOTHROW(static_cast<void>(assets.material(assets.defaultMaterial())));
}

// --- Scripts with exact times -------------------------------------------------------------------------------------

TEST_CASE("the registry creates scripts by name and explains unknown names")
{
    ScriptRegistryImpl registry;
    registerBuiltinScripts(registry);
    ParamsImpl params;

    CHECK(registry.has("Spin"));
    CHECK(registry.has("Orbit"));
    CHECK(registry.has("FlyCamera"));
    CHECK_FALSE(registry.has("Dance"));
    Script* spin = registry.create("Spin", params);
    CHECK(spin != nullptr);
    spin->destroy();

    CHECK_THROWS_WITH_AS(static_cast<void>(registry.create("Dance", params)), doctest::Contains("Unknown script 'Dance'"), std::out_of_range);
    CHECK_THROWS_WITH_AS(static_cast<void>(registry.create("Dance", params)), doctest::Contains("Spin"), std::out_of_range);
}

TEST_CASE("a script receives the time of each frame")
{
    class Recorder final : public Script {
    public:
        double* delta;
        explicit Recorder(double* d) : delta(d) {}
        void onUpdate(ScriptContext& context) override { *delta = context.deltaTime; }
    };

    World world;
    double lastDelta = 0.0;
    world.scene.addScript<Recorder>(world.scene.createEntity("Thing"), &lastDelta);
    world.update(0.016, 0.016);
    world.update(0.010, 0.026);
    CHECK(lastDelta == doctest::Approx(0.010));
}

TEST_CASE("Spin turns an entity as a pure function of time")
{
    World world;
    ParamsImpl params;
    params.set("speed", 90.0); // degrees per second
    params.set("axis", Vec3::unitY());
    const Entity entity = world.scene.createEntity("Wheel");
    world.addScript(entity, "Spin", params);

    world.update(0.0, 0.0);
    CHECK(world.scene.transform(entity).forward().z == doctest::Approx(-1.0f));
    world.update(0.0, 1.0); // 90 degrees about Y: facing -X
    CHECK(world.scene.transform(entity).forward().x == doctest::Approx(-1.0f));
    world.update(0.0, 2.0); // 180 degrees: facing +Z
    CHECK(world.scene.transform(entity).forward().z == doctest::Approx(1.0f));
    world.update(0.0, 1.0); // going back in time gives the same pose again
    CHECK(world.scene.transform(entity).forward().x == doctest::Approx(-1.0f));
}

TEST_CASE("Orbit moves an entity on a circle around its centre")
{
    World world;
    ParamsImpl params;
    params.set("center", Vec3{1.0f, 5.0f, 0.0f});
    params.set("radius", 2.0);
    params.set("speed", 90.0);
    const Entity entity = world.scene.createEntity("Moon");
    world.addScript(entity, "Orbit", params);

    world.update(0.0, 0.0);
    CHECK(world.scene.transform(entity).position.x == doctest::Approx(3.0f));
    world.update(0.0, 1.0); // a quarter of a turn
    const Vec3 position = world.scene.transform(entity).position;
    CHECK(position.x == doctest::Approx(1.0f).epsilon(0.001));
    CHECK(position.z == doctest::Approx(2.0f));
    CHECK(position.y == doctest::Approx(5.0f));
}

TEST_CASE("FlyCamera moves with the keys and looks around with the mouse")
{
    World world;
    const Entity camera = world.scene.createEntity("Camera");
    ParamsImpl params;
    params.set("moveSpeed", 4.0);
    world.addScript(camera, "FlyCamera", params);

    world.update(0.0, 0.0); // start

    world.input.keyEvent(Key::W, true); // half a second at 4 units per second forward (-Z) is 2 units
    world.update(0.5, 0.5);
    CHECK(world.scene.transform(camera).position.z == doctest::Approx(-2.0f));
    CHECK(world.scene.transform(camera).position.x == doctest::Approx(0.0f));
    world.input.keyEvent(Key::W, false);

    world.input.newFrame(); // mouse movement without the right button does nothing
    world.input.cursorEvent(100.0, 100.0);
    world.input.cursorEvent(200.0, 100.0);
    world.update(0.0, 0.5);
    CHECK(world.scene.transform(camera).forward().z == doctest::Approx(-1.0f));

    world.input.newFrame(); // with the right button held, moving right turns the camera right
    world.input.mouseButtonEvent(MouseButton::Right, true);
    world.input.cursorEvent(1100.0, 100.0);
    world.update(0.0, 0.6);
    CHECK(world.scene.transform(camera).forward().x > 0.5f);
}

// --- The renderer on the null backend -----------------------------------------------------------------------------

TEST_CASE("the renderer creates its resources once and draws the whole scene every frame")
{
    NullWorld world;

    const Rhi::Null::NullStats created = world.device.stats();
    CHECK(created.pipelines == 1);
    CHECK(created.textures == 2);         // the default material's white pixel and the demo's checkerboard
    CHECK(created.bindGroupLayouts == 2); // frame uniforms and materials
    CHECK(created.bindGroups == 4);       // two materials plus one per frame in flight
    CHECK(created.buffers == 4);          // cube vertices and indices, plus one uniform buffer per frame in flight

    for (int i = 0; i < 3; ++i) world.renderer.drawFrame(world.scene);

    const Rhi::Null::NullStats drawn = world.device.stats();
    CHECK(drawn.frames == 3);
    CHECK(drawn.renderPasses == 3);
    CHECK(drawn.draws == 9); // three objects per frame
    CHECK(drawn.indices == 9u * 36u);
    CHECK(drawn.bindGroupBinds == 6);
    CHECK(drawn.pushConstantBytes == 9u * 64u);
    CHECK(drawn.buffers == created.buffers);
    CHECK(drawn.pipelines == created.pipelines);
}

TEST_CASE("the frame index cycles through the frames in flight")
{
    NullWorld world;
    CHECK(world.target->framesInFlight() == 2);
    CHECK(world.target->frameIndex() == 0);
    world.renderer.drawFrame(world.scene);
    CHECK(world.target->frameIndex() == 1);
    world.renderer.drawFrame(world.scene);
    CHECK(world.target->frameIndex() == 0);
}

TEST_CASE("a minimized window skips the frame instead of drawing")
{
    Rhi::Null::NullDevice device;
    Rhi::Extent windowSize{800, 600};
    const Rhi::NativeWindow window{nullptr, [&]() { return windowSize; }};
    auto target = device.createWindowTarget(window);
    AssetsImpl assets(device);
    ScriptRegistryImpl registry;
    SceneImpl scene(assets, registry);
    Renderer renderer(device, *target, assets);

    windowSize = {0, 0}; // minimized
    renderer.drawFrame(scene);
    CHECK(device.stats().frames == 0);

    windowSize = {1024, 576}; // restored at a different size
    renderer.drawFrame(scene);
    CHECK(device.stats().frames == 1);
    CHECK(target->extent() == Rhi::Extent{1024, 576});
}

TEST_CASE("the renderer draws an imported model together with the demo scene")
{
    NullWorld world;
    const ModelHandle model = world.assets.loadModel(sampleModel);
    REQUIRE(model.valid());
    std::vector<Entity> created(2);
    world.scene.instantiate(model, Transform{}, created.data(), created.size());

    world.renderer.drawFrame(world.scene);

    const Rhi::Null::NullStats stats = world.device.stats();
    CHECK(stats.draws == 5);                      // three demo objects plus the model's two parts
    CHECK(stats.indices == 3u * 36u + 36u + 18u); // cubes, the crate and the pyramid
    CHECK(stats.bindGroupBinds >= 4);
}

TEST_CASE("entities without a mesh, or without a valid mesh handle, are not drawn")
{
    Rhi::Null::NullDevice device;
    auto target = device.createOffscreenTarget({64, 64});
    AssetsImpl assets(device);
    ScriptRegistryImpl registry;
    SceneImpl scene(assets, registry);
    scene.createEntity("Empty marker");                    // no MeshRenderer at all
    scene.setMesh(scene.createEntity("Unset mesh"), MeshHandle{}); // invalid handle
    Renderer renderer(device, *target, assets);

    renderer.drawFrame(scene);
    CHECK(device.stats().draws == 0);
    CHECK(device.stats().frames == 1);
}

TEST_CASE("the null backend rejects wrong use of the interface")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice; // through the interface, as the engine uses it (default arguments live there)
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);

    SUBCASE("drawing outside a rendering pass") {
        CHECK_THROWS_AS(commands->drawIndexed(3), std::logic_error);
    }
    SUBCASE("binding a group before a pipeline") {
        auto layout = device.createBindGroupLayout({{{0, Rhi::BindingType::UniformBuffer, Rhi::ShaderStage::Vertex}}});
        auto buffer = device.createBuffer({64, Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuWritable});
        const Rhi::BindGroupEntry entry{0, buffer.get(), nullptr};
        auto group = device.createBindGroup(*layout, {&entry, 1});
        commands->beginRendering({});
        CHECK_THROWS_AS(commands->setBindGroup(0, *group), std::logic_error);
        commands->endRendering();
    }
    SUBCASE("a bind group entry that does not match the layout") {
        auto layout = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
        auto buffer = device.createBuffer({64, Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuWritable});
        const Rhi::BindGroupEntry entry{0, buffer.get(), nullptr};
        CHECK_THROWS_AS(static_cast<void>(device.createBindGroup(*layout, {&entry, 1})), std::invalid_argument);
    }
    SUBCASE("writing to a GPU-only buffer") {
        auto buffer = device.createBuffer({16, Rhi::BufferUsage::Vertex, Rhi::MemoryKind::GpuOnly});
        const char byte = 0;
        CHECK_THROWS_AS(buffer->write(&byte, 1), std::logic_error);
    }
    target->endFrame();
}

TEST_CASE("offscreen readback returns the clear colour the renderer used")
{
    NullWorld world;
    world.renderer.drawFrame(world.scene);

    const ImageData image = world.target->readback();
    CHECK(image.width == 640);
    CHECK(image.height == 360);
    CHECK(image.pixels.size() == 640u * 360u * 4u);
    CHECK(image.pixels[0] == 5);
    CHECK(image.pixels[2] == 13);
    CHECK(image.pixels[3] == 255);
}

// --- Shaders ------------------------------------------------------------------------------------------------------

TEST_CASE("the shaders are inside the library and are valid SPIR-V")
{
    for (const char* name : {"mesh.vert", "mesh.frag"}) {
        const std::vector<uint32_t> words = Rhi::Vulkan::embeddedSpirv(name);
        REQUIRE(words.size() > 5);
        CHECK(words[0] == 0x07230203u); // the SPIR-V magic number
    }
}

TEST_CASE("asking for a shader that does not exist lists the known ones")
{
    CHECK_THROWS_WITH_AS(static_cast<void>(Rhi::Vulkan::embeddedSpirv("water.frag")), doctest::Contains("mesh.vert"), std::out_of_range);
}

// --- Textures: mip levels and sampling options ----------------------------------------------------------------------

TEST_CASE("a full mip chain halves the picture down to one pixel")
{
    CHECK(Rhi::fullMipChain(1, 1) == 1);
    CHECK(Rhi::fullMipChain(2, 2) == 2);
    CHECK(Rhi::fullMipChain(256, 256) == 9);
    CHECK(Rhi::fullMipChain(100, 37) == 7);   // 100, 50, 25, 12, 6, 3, 1
    CHECK(Rhi::fullMipChain(1, 1024) == 11);  // decided by the larger side
    CHECK(Rhi::fullMipChain(1024, 1) == 11);
    CHECK(Rhi::fullMipChain(3, 3) == 2);      // 3, 1
}

TEST_CASE("the null backend resolves and checks the mip levels of a texture")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    const std::vector<uint8_t> pixels(64 * 32 * 4, 255);

    SUBCASE("0 means the full chain") {
        const auto texture = device.createTexture({64, 32, Rhi::Format::Rgba8Srgb, 0, {}}, pixels.data());
        CHECK(texture->mipLevels() == 7); // 64, 32, 16, 8, 4, 2, 1
        CHECK(nullDevice.stats().textureMipLevels == 7);
    }
    SUBCASE("1 means no mipmaps") {
        const auto texture = device.createTexture({64, 32, Rhi::Format::Rgba8Srgb, 1, {}}, pixels.data());
        CHECK(texture->mipLevels() == 1);
    }
    SUBCASE("more than a full chain is an error") {
        CHECK_THROWS_AS(static_cast<void>(device.createTexture({64, 32, Rhi::Format::Rgba8Srgb, 8, {}}, pixels.data())), std::invalid_argument);
    }
    SUBCASE("a texture needs a size") {
        CHECK_THROWS_AS(static_cast<void>(device.createTexture({0, 32, Rhi::Format::Rgba8Srgb, 0, {}}, pixels.data())), std::invalid_argument);
    }
    SUBCASE("anisotropy below 1 is an error") {
        Rhi::TextureDesc desc{64, 32, Rhi::Format::Rgba8Srgb, 0, {}};
        desc.sampler.anisotropy = 0.5f;
        CHECK_THROWS_AS(static_cast<void>(device.createTexture(desc, pixels.data())), std::invalid_argument);
    }
}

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

TEST_CASE("scene file materials can set their texture options")
{
    const auto write = [](const std::string& name, const std::string& json) {
        const auto path = std::filesystem::temp_directory_path() / name;
        std::ofstream(path) << json;
        return path;
    };
    const std::string image = std::string(LENS_RESOURCE_DIR) + "/models/checker.png"; // 64x64: 7 mip levels

    World world;
    const size_t before = world.device.stats().textureMipLevels;

    SUBCASE("defaults give a full mip chain") {
        const auto path = write("lens_tex_default.json", R"({ "materials": [ { "name": "a", "image": ")" + image + R"(" } ] })");
        loadSceneFile(path, world.scene, world.assets, world.registry);
        std::filesystem::remove(path);
        CHECK(world.device.stats().textureMipLevels == before + 7);
    }
    SUBCASE("mipmaps can be turned off, filter and wrap can be chosen") {
        const auto path = write("lens_tex_options.json", R"({ "materials": [ { "name": "b", "image": ")" + image +
                                R"(", "mipmaps": false, "filter": "nearest", "wrap": ["clamp", "mirror"], "anisotropy": 4 } ] })");
        loadSceneFile(path, world.scene, world.assets, world.registry);
        std::filesystem::remove(path);
        CHECK(world.device.stats().textureMipLevels == before + 1);
        CHECK(world.assets.findMaterial("b").valid());
    }
    SUBCASE("wrap can be one name for both directions") {
        const auto path = write("lens_tex_wrap.json", R"({ "materials": [ { "name": "c", "image": ")" + image + R"(", "wrap": "clamp" } ] })");
        CHECK_NOTHROW(loadSceneFile(path, world.scene, world.assets, world.registry));
        std::filesystem::remove(path);
    }
    SUBCASE("mistakes name the file and the problem") {
        const auto check = [&](const std::string& options, const std::string& expected) {
            const auto path = write("lens_tex_bad.json", R"({ "materials": [ { "name": "x", "image": ")" + image + R"(", )" + options + " } ] }");
            CHECK_THROWS_WITH_AS(static_cast<void>(loadSceneFile(path, world.scene, world.assets, world.registry)),
                                 doctest::Contains(expected.c_str()), std::runtime_error);
            std::filesystem::remove(path);
        };
        check(R"("filter": "bilinear")", "unknown filter 'bilinear'");
        check(R"("wrap": "tile")", "unknown wrap 'tile'");
        check(R"("wrap": ["repeat"])", "[horizontal, vertical]");
        check(R"("anisotropy": 0)", "anisotropy must be at least 1");
        check(R"("mipmaps": "yes")", "lens_tex_bad.json");
    }
}

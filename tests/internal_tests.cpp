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
#include "engine/ControlHints.hpp"
#include "engine/Lights.hpp"
#include "engine/OverlayContent.hpp"
#include "engine/OverlayFont.hpp"
#include "engine/Renderer.hpp"
#include "engine/SceneImpl.hpp"
#include "engine/SceneLoader.hpp"
#include "engine/SettingsImpl.hpp"
#include "engine/StatsCollector.hpp"
#include "engine/ScriptSystem.hpp"
#include "platform/Clock.hpp"
#include "platform/ImageIO.hpp"
#include "platform/InputImpl.hpp"
#include "platform/KeyNames.hpp"
#include "platform/ProcessInfo.hpp"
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

// --- Settings -----------------------------------------------------------------------------------------------------

namespace {

    Capabilities windowCapabilities()
    {
        Capabilities capabilities;
        capabilities.vsyncModes = 0b110; // On and LowLatency, but no way to turn vsync off
        capabilities.windowModes = 0b111;
        capabilities.maxAnisotropy = 8.0f;
        return capabilities;
    }

    std::filesystem::path settingsPath(const std::string& name)
    {
        return std::filesystem::temp_directory_path() / name;
    }

} // namespace

TEST_CASE("settings that fit the machine are left alone")
{
    EngineSettings wanted;
    wanted.graphics.anisotropy = 8.0f; // the machine's limit
    bool adjusted = true;
    const EngineSettings result = clampSettings(wanted, windowCapabilities(), &adjusted);
    CHECK_FALSE(adjusted);
    CHECK(result.graphics.vsync == VsyncMode::On);
    CHECK(result.graphics.anisotropy == doctest::Approx(8.0f));
}

TEST_CASE("the default anisotropy is limited to what the GPU can do")
{
    bool adjusted = false;
    const EngineSettings result = clampSettings(EngineSettings{}, windowCapabilities(), &adjusted); // asks for 16, the machine has 8
    CHECK(adjusted);
    CHECK(result.graphics.anisotropy == doctest::Approx(8.0f));
}

TEST_CASE("settings are limited to what the machine supports")
{
    EngineSettings wanted;
    wanted.graphics.vsync = VsyncMode::Off;               // not offered
    wanted.graphics.windowSize = {10, 100000};            // too small, too large
    wanted.graphics.anisotropy = 100.0f;                  // above the GPU's limit
    Capabilities capabilities = windowCapabilities();
    capabilities.windowModes = 0b001;                     // only windowed
    wanted.graphics.windowMode = WindowMode::Fullscreen;  // not offered

    bool adjusted = false;
    const EngineSettings result = clampSettings(wanted, capabilities, &adjusted);
    CHECK(adjusted);
    CHECK(result.graphics.vsync == VsyncMode::On);
    CHECK(result.graphics.windowMode == WindowMode::Windowed);
    CHECK(result.graphics.windowSize.width == minimumWindowSide);
    CHECK(result.graphics.windowSize.height == maximumWindowSide);
    CHECK(result.graphics.anisotropy == doctest::Approx(8.0f));
}

TEST_CASE("fullscreen becomes borderless where it is not offered, and windowed where nothing is")
{
    Capabilities noFullscreen = windowCapabilities();
    noFullscreen.windowModes = 0b011; // windowed and borderless: like macOS
    EngineSettings wanted;
    wanted.graphics.windowMode = WindowMode::Fullscreen;

    bool adjusted = false;
    EngineSettings result = clampSettings(wanted, noFullscreen, &adjusted);
    CHECK(adjusted);
    CHECK(result.graphics.windowMode == WindowMode::Borderless);   // the closest thing: the whole screen

    Capabilities noWindow = windowCapabilities();
    noWindow.windowModes = 0;                                       // no window at all
    CHECK(clampSettings(wanted, noWindow, nullptr).graphics.windowMode == WindowMode::Windowed);

    wanted.graphics.windowMode = WindowMode::Borderless;
    noFullscreen.windowModes = 0b001;                               // only windowed
    CHECK(clampSettings(wanted, noFullscreen, nullptr).graphics.windowMode == WindowMode::Windowed);
}

TEST_CASE("the overlay scale is limited and survives a file")
{
    EngineSettings wanted;
    wanted.developer.overlayScale = 100.0f;
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).developer.overlayScale == doctest::Approx(maximumOverlayScale));
    wanted.developer.overlayScale = 0.0f;
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).developer.overlayScale == doctest::Approx(minimumOverlayScale));
    wanted.developer.overlayScale = std::nanf("");
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).developer.overlayScale == doctest::Approx(1.0f));
    wanted.developer.overlayScale = 1.5f;
    bool adjusted = true;
    CHECK(clampSettings(wanted, windowCapabilities(), &adjusted).developer.overlayScale == doctest::Approx(1.5f));
    CHECK(adjusted); // only because the default anisotropy of 16 is above this machine's 8

    const auto path = settingsPath("lens_settings_overlayscale.json");
    saveSettingsFile(path, wanted);
    EngineSettings loaded;
    loadSettingsFile(path, loaded);
    std::filesystem::remove(path);
    CHECK(loaded.developer.overlayScale == doctest::Approx(1.5f));
}

TEST_CASE("nonsense anisotropy becomes off")
{
    EngineSettings wanted;
    wanted.graphics.anisotropy = std::nanf("");
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).graphics.anisotropy == doctest::Approx(1.0f));
    wanted.graphics.anisotropy = -3.0f;
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).graphics.anisotropy == doctest::Approx(1.0f));
}

TEST_CASE("nextVsyncMode cycles through the supported modes")
{
    Capabilities capabilities;
    capabilities.vsyncModes = 0b111; // all three
    CHECK(nextVsyncMode(capabilities, VsyncMode::Off) == VsyncMode::On);
    CHECK(nextVsyncMode(capabilities, VsyncMode::On) == VsyncMode::LowLatency);
    CHECK(nextVsyncMode(capabilities, VsyncMode::LowLatency) == VsyncMode::Off);

    capabilities.vsyncModes = 0b011; // Off and On only (macOS offers no mailbox mode)
    CHECK(nextVsyncMode(capabilities, VsyncMode::On) == VsyncMode::Off); // LowLatency is skipped
    CHECK(nextVsyncMode(capabilities, VsyncMode::Off) == VsyncMode::On);

    capabilities.vsyncModes = 0b010; // only On
    CHECK(nextVsyncMode(capabilities, VsyncMode::On) == VsyncMode::On);
}

TEST_CASE("every key has a name that finds it again")
{
    for (size_t i = 0; i < static_cast<size_t>(Key::Count); ++i) {
        const auto key = static_cast<Key>(i);
        CHECK(keyFromName(keyName(key)) == key);
    }
    CHECK(keyFromName("f3") == Key::F3);      // any capitalisation
    CHECK(keyFromName("nonsense") == Key::Count);
    CHECK(keyName(Key::Count) == "none");
}

TEST_CASE("settings survive a trip through a file")
{
    EngineSettings original;
    original.graphics.vsync = VsyncMode::LowLatency;
    original.graphics.windowMode = WindowMode::Borderless;
    original.graphics.windowSize = {1920, 1080};
    original.graphics.anisotropy = 4.0f;
    original.developer.collectStats = false;
    original.developer.enabled = true;
    original.developer.overlay = false;
    original.developer.overlayKey = Key::F9;

    const auto path = settingsPath("lens_settings_roundtrip.json");
    saveSettingsFile(path, original);
    EngineSettings loaded;
    loadSettingsFile(path, loaded);
    std::filesystem::remove(path);

    CHECK(loaded.graphics.vsync == VsyncMode::LowLatency);
    CHECK(loaded.graphics.windowMode == WindowMode::Borderless);
    CHECK(loaded.graphics.windowSize == SizeI{1920, 1080});
    CHECK(loaded.graphics.anisotropy == doctest::Approx(4.0f));
    CHECK_FALSE(loaded.developer.collectStats);
    CHECK(loaded.developer.enabled);
    CHECK_FALSE(loaded.developer.overlay);
    CHECK(loaded.developer.overlayKey == Key::F9);
}

TEST_CASE("a settings file may hold only some of the settings, and unknown things are ignored")
{
    const auto path = settingsPath("lens_settings_partial.json");
    std::ofstream(path) << R"({
        // comments are allowed
        "version": 99,
        "somethingNew": [1, 2, 3],
        "graphics": { "vsync": "off", "futureOption": true, "anisotropy": "lots", "windowMode": "sideways" },
        "developer": { "overlayKey": "none" }
    })";

    EngineSettings settings;
    settings.graphics.anisotropy = 4.0f;
    settings.graphics.windowMode = WindowMode::Fullscreen;
    loadSettingsFile(path, settings);
    std::filesystem::remove(path);

    CHECK(settings.graphics.vsync == VsyncMode::Off);                   // read
    CHECK(settings.graphics.anisotropy == doctest::Approx(4.0f));        // "lots" is not a number: kept
    CHECK(settings.graphics.windowMode == WindowMode::Fullscreen);       // "sideways" is not a mode: kept
    CHECK(settings.graphics.windowSize == SizeI{1280, 720});             // not in the file: kept
    CHECK(settings.developer.overlayKey == Key::Count);                  // "none" means no key
}

TEST_CASE("settings file errors name the file")
{
    EngineSettings settings;
    CHECK_THROWS_WITH_AS(loadSettingsFile("/no/such/settings.json", settings), doctest::Contains("settings.json"), std::runtime_error);

    const auto broken = settingsPath("lens_settings_broken.json");
    std::ofstream(broken) << "{ \"graphics\": ";
    CHECK_THROWS_WITH_AS(loadSettingsFile(broken, settings), doctest::Contains("lens_settings_broken.json"), std::runtime_error);
    std::filesystem::remove(broken);

    const auto array = settingsPath("lens_settings_array.json");
    std::ofstream(array) << "[1, 2]";
    CHECK_THROWS_WITH_AS(loadSettingsFile(array, settings), doctest::Contains("JSON object"), std::runtime_error);
    std::filesystem::remove(array);

    CHECK_THROWS_WITH_AS(saveSettingsFile("/no/such/folder/settings.json", settings), doctest::Contains("cannot be written"), std::runtime_error);
}

// --- Rendering interface: vsync, anisotropy ceiling, memory ---------------------------------------------------------

TEST_CASE("the null backend counts anisotropy ceiling changes and checks the value")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    CHECK(device.maxAnisotropy() == doctest::Approx(16.0f));

    device.setAnisotropyCeiling(4.0f);
    CHECK(nullDevice.stats().anisotropyCeiling == doctest::Approx(4.0f));
    CHECK(nullDevice.stats().anisotropyChanges == 1);
    CHECK_THROWS_AS(device.setAnisotropyCeiling(0.5f), std::invalid_argument);
}

TEST_CASE("a window target remembers its pacing mode")
{
    Rhi::Null::NullDevice device;
    const Rhi::NativeWindow window{nullptr, []() { return Rhi::Extent{640, 360}; }};
    auto target = device.createWindowTarget(window);
    CHECK(target->vsync() == Rhi::VsyncMode::On);
    CHECK((target->supportedVsyncModes() & Rhi::vsyncBit(Rhi::VsyncMode::Off)) != 0);
    target->setVsync(Rhi::VsyncMode::LowLatency);
    CHECK(target->vsync() == Rhi::VsyncMode::LowLatency);
}

TEST_CASE("memory usage follows the buffers and textures that exist")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    CHECK(device.memoryUsage().used == 0);

    {
        const auto buffer = device.createBuffer({1000, Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuWritable});
        CHECK(device.memoryUsage().used == 1000);

        const std::vector<uint8_t> pixels(8 * 8 * 4, 0);
        const auto texture = device.createTexture({8, 8, Rhi::Format::Rgba8Srgb, 0, {}}, pixels.data()); // 8, 4, 2, 1
        CHECK(device.memoryUsage().used == 1000 + (64 + 16 + 4 + 1) * 4);
    }
    CHECK(device.memoryUsage().used == 0); // freed again
}

// --- Statistics ---------------------------------------------------------------------------------------------------

TEST_CASE("frame time statistics are computed from the recent frames")
{
    StatsCollector collector;
    for (const double milliseconds : {10.0, 20.0, 30.0}) collector.addFrameTime(milliseconds);

    const FrameTimeStats& frameTime = collector.stats().frameTime;
    CHECK(frameTime.latest == doctest::Approx(30.0));
    CHECK(frameTime.average == doctest::Approx(20.0));
    CHECK(frameTime.minimum == doctest::Approx(10.0));
    CHECK(frameTime.maximum == doctest::Approx(30.0));
    CHECK(collector.stats().fps == doctest::Approx(50.0)); // 1000 / 20
}

TEST_CASE("only the last 120 frames count, and the history is oldest first")
{
    StatsCollector collector;
    for (int i = 1; i <= 200; ++i) collector.addFrameTime(static_cast<double>(i)); // 1 .. 200

    REQUIRE(collector.historyCount() == StatsCollector::historySize);
    CHECK(collector.historyAt(0) == doctest::Approx(81.0));    // 200 - 120 + 1
    CHECK(collector.historyAt(119) == doctest::Approx(200.0));
    CHECK(collector.stats().frameTime.minimum == doctest::Approx(81.0));
    CHECK(collector.stats().frameTime.maximum == doctest::Approx(200.0));
    CHECK(collector.historyAt(120) == 0.0); // past the end
}

TEST_CASE("the one percent low is the slowest frames, not the average")
{
    StatsCollector collector;
    for (int i = 0; i < 119; ++i) collector.addFrameTime(10.0);
    collector.addFrameTime(100.0); // one stutter in 120 frames

    CHECK(collector.stats().frameTime.average == doctest::Approx(10.75));
    CHECK(collector.stats().frameTime.maximum == doctest::Approx(100.0));
    // 99th percentile of 120 values is the 119th: with a single outlier that is still 10, the outlier is the 120th.
    CHECK(collector.stats().frameTime.onePercentLow == doctest::Approx(10.0));

    collector.addFrameTime(100.0); // two stutters now
    CHECK(collector.stats().frameTime.onePercentLow == doctest::Approx(100.0));
}

TEST_CASE("the operating system reports memory and CPU time of this program")
{
    CHECK(processMemoryBytes() > 1'000'000); // a running program uses more than a megabyte
    const double before = processCpuSeconds();
    volatile double sink = 0.0;
    for (int i = 0; i < 5'000'000; ++i) sink = sink + std::sqrt(static_cast<double>(i));
    CHECK(processCpuSeconds() >= before);
}

TEST_CASE("the renderer reports what it drew")
{
    NullWorld world;
    const RenderStats stats = world.renderer.drawFrame(world.scene);
    CHECK(stats.drawCalls == 3);          // floor and two cubes
    CHECK(stats.triangles == 3u * 12u);   // a cube has 12 triangles
    CHECK(stats.acquireMs >= 0.0);
    CHECK(stats.recordMs >= 0.0);
    CHECK(stats.presentMs >= 0.0);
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

// --- The developer overlay -------------------------------------------------------------------------------------------

TEST_CASE("the overlay font is baked at the size that was asked for")
{
    const OverlayFont small(12);
    const OverlayFont large(24);

    CHECK(small.pixelHeight() == 12);
    CHECK(small.advance() > 4.0f);                  // a letter is several pixels wide
    CHECK(large.advance() > small.advance() * 1.8f); // and twice the height means about twice the width
    CHECK(small.lineHeight() >= 12.0f);             // a line is at least as tall as the letters
    CHECK(small.ascent() > 0.0f);
    CHECK(small.ascent() < small.lineHeight());
    CHECK_THROWS_AS(OverlayFont(2), std::invalid_argument);
}

TEST_CASE("the overlay font is monospace and has every plain ASCII character")
{
    const OverlayFont font(16);
    for (int code = 32; code <= 126; ++code) {
        REQUIRE(font.glyph(static_cast<char>(code)) != nullptr);
    }
    CHECK(font.glyph('\xE9') == nullptr); // e with an accent is not in the baked range
    CHECK(font.glyph('\n') == nullptr);

    const float width = font.glyph('W')->advance;
    CHECK(font.glyph('i')->advance == doctest::Approx(width));
    CHECK(font.glyph('.')->advance == doctest::Approx(width));
    CHECK(font.advance() == doctest::Approx(width));
    CHECK(font.textWidth("abcde") == doctest::Approx(5.0f * width));
}

TEST_CASE("the font atlas holds smooth letter pictures and a solid block")
{
    const OverlayFont font(20);
    const ImageData& atlas = font.atlas();
    REQUIRE(atlas.width == atlas.height);
    REQUIRE(atlas.pixels.size() == static_cast<size_t>(atlas.width) * atlas.height * 4);

    const auto alphaAt = [&](int x, int y) { return atlas.pixels[(static_cast<size_t>(y) * atlas.width + static_cast<size_t>(x)) * 4 + 3]; };
    const auto colorAt = [&](int x, int y) { return atlas.pixels[(static_cast<size_t>(y) * atlas.width + static_cast<size_t>(x)) * 4]; };

    // A letter has pixels, and an anti-aliased one has edge pixels between fully off and fully on.
    const BakedGlyph& letter = *font.glyph('O');
    int covered = 0;
    int partial = 0;
    for (int y = static_cast<int>(letter.y0); y < static_cast<int>(letter.y1); ++y) {
        for (int x = static_cast<int>(letter.x0); x < static_cast<int>(letter.x1); ++x) {
            if (alphaAt(x, y) > 0) ++covered;
            if (alphaAt(x, y) > 20 && alphaAt(x, y) < 235) ++partial;
            CHECK(colorAt(x, y) == 255); // the colour is white; the alpha channel carries the shape
        }
    }
    CHECK(covered > 20);
    CHECK(partial > 4);

    // A space draws nothing.
    const BakedGlyph& space = *font.glyph(' ');
    CHECK((space.x1 - space.x0) * (space.y1 - space.y0) <= 1.0f);

    // The solid block in the corner is fully opaque.
    const BakedGlyph solid = font.solid();
    for (int y = static_cast<int>(solid.y0); y < static_cast<int>(solid.y1); ++y) {
        for (int x = static_cast<int>(solid.x0); x < static_cast<int>(solid.x1); ++x) CHECK(alphaAt(x, y) == 255);
    }
}

TEST_CASE("every drawn letter becomes one rectangle, spaces none")
{
    const OverlayFont font(14);
    OverlayBuilder builder;
    builder.text(0.0f, 0.0f, font, "FPS 60", {255, 255, 255, 255});
    CHECK(builder.quadCount() == 5); // F P S 6 0, the space draws nothing
    CHECK(builder.vertices().size() == 20);

    builder.rect(10.0f, 20.0f, 30.0f, 40.0f, {1, 2, 3, 4}, font);
    CHECK(builder.quadCount() == 6);
    const OverlayVertex& corner = builder.vertices()[20];
    CHECK(corner.x == doctest::Approx(10.0f));
    CHECK(corner.y == doctest::Approx(20.0f));
    CHECK(corner.r == 1);
    CHECK(corner.a == 4);
    CHECK(builder.vertices()[22].x == doctest::Approx(40.0f)); // the opposite corner
    CHECK(builder.vertices()[22].y == doctest::Approx(60.0f));

    builder.clear();
    CHECK(builder.quadCount() == 0);
    builder.text(0.0f, 0.0f, font, "\xE9\n", {255, 255, 255, 255}); // characters the font does not have draw nothing
    CHECK(builder.quadCount() == 0);
}

TEST_CASE("letters are drawn at whole pixel positions, one advance apart")
{
    const OverlayFont font(15);
    OverlayBuilder builder;
    builder.text(100.0f, 50.0f, font, "MMMM", {255, 255, 255, 255});
    REQUIRE(builder.quadCount() == 4);
    const auto& v = builder.vertices();
    for (size_t i = 0; i < 4; ++i) {
        CHECK(v[i * 4].x == doctest::Approx(std::round(v[i * 4].x))); // crisp: no fraction of a pixel
        CHECK(v[i * 4].y == doctest::Approx(std::round(v[i * 4].y)));
        // The picture is drawn at its own size in the atlas: one atlas pixel is one screen pixel.
        const BakedGlyph& m = *font.glyph('M');
        CHECK(v[i * 4 + 1].x - v[i * 4].x == doctest::Approx(m.x1 - m.x0));
        CHECK(v[i * 4 + 3].y - v[i * 4].y == doctest::Approx(m.y1 - m.y0));
    }
    // Neighbouring letters are one advance apart, to within the rounding of each position.
    CHECK(std::abs((v[4].x - v[0].x) - font.advance()) <= 1.0f);
    CHECK(std::abs((v[12].x - v[0].x) - 3.0f * font.advance()) <= 1.0f);
}

TEST_CASE("sizes and counts are written in readable units")
{
    CHECK(formatBytes(512) == "512 B");
    CHECK(formatBytes(1536) == "1.5 KB");
    CHECK(formatBytes(12'900'000) == "12.3 MB");
    CHECK(formatBytes(3ull * 1024 * 1024 * 1024) == "3.00 GB");
    CHECK(formatCount(950) == "950");
    CHECK(formatCount(1234) == "1.2K");
    CHECK(formatCount(3'400'000) == "3.4M");
}

TEST_CASE("the overlay shows the main numbers")
{
    EngineStats stats;
    stats.fps = 59.94;
    stats.frameTime.average = 16.68;
    stats.drawCalls = 12;
    stats.triangles = 1500;
    stats.entities = 20;
    stats.memory.gpuUsed = 12ull * 1024 * 1024;
    stats.memory.gpuBudget = 2ull * 1024 * 1024 * 1024;
    stats.cpuLoad = 0.5;
    const OverlayInfo info{"0.1.0", "Test GPU", "VULKAN", "ON", {}};

    const std::vector<std::string> lines = overlayLines(stats, info);
    const auto has = [&](const std::string& part) {
        for (const std::string& line : lines) {
            if (line.find(part) != std::string::npos) return true;
        }
        return false;
    };
    CHECK(has("Test GPU"));
    CHECK(has("vsync ON"));
    CHECK(has("59.9 fps"));
    CHECK(has("draws 12"));
    CHECK(has("triangles 1.5K"));
    CHECK(has("entities 20"));
    CHECK(has("12.0 MB of 2.00 GB"));
    CHECK(has("cpu 0.50 cores"));

    const OverlayFont font(12);
    for (const std::string& line : lines) {
        for (const char character : line) CHECK(font.glyph(character) != nullptr); // everything shown can be drawn
    }
}

TEST_CASE("the overlay font size depends on the screen's pixel density, not on the size of the picture")
{
    CHECK(overlayFontHeight(1.0f) == 12);           // an ordinary screen: 12 pixels
    CHECK(overlayFontHeight(2.0f) == 24);           // a Retina screen: the same 12 points, twice the pixels
    CHECK(overlayFontHeight(1.5f) == 18);
    CHECK(overlayFontHeight(2.0f, 1.0f) == overlayFontHeight(2.0f)); // the size of the window is not an input at all

    CHECK(overlayFontHeight(1.0f, 2.0f) == 24);     // the user's overlay scale multiplies it
    CHECK(overlayFontHeight(2.0f, 0.5f) == 12);
    CHECK(overlayFontHeight(0.01f) == 8);           // limits: never unreadably small
    CHECK(overlayFontHeight(100.0f, 4.0f) == 128);  // or huge
    CHECK(overlayFontHeight(std::nanf("")) == 12);  // nonsense falls back to the default
    CHECK(overlayFontHeight(-1.0f) == 12);
}

TEST_CASE("the whole overlay fits in the budget and the panel holds all the text")
{
    StatsCollector collector;
    for (int i = 0; i < 200; ++i) collector.addFrameTime(8.0 + static_cast<double>(i % 5));
    const OverlayFont font(overlayFontHeight(1.0f));
    OverlayBuilder builder;
    buildOverlay(builder, collector, {"0.1.0", "Test GPU", "VULKAN", "ON", {}}, font);

    CHECK(builder.quadCount() > 100);
    CHECK(builder.quadCount() < OverlayRenderer::maxQuads);
    // The first rectangle is the panel; every other rectangle lies inside it.
    const auto& v = builder.vertices();
    const float panelRight = v[1].x;
    const float panelBottom = v[2].y;
    for (size_t quad = 1; quad < builder.quadCount(); ++quad) {
        CHECK(v[quad * 4].x >= v[0].x);
        CHECK(v[quad * 4 + 2].x <= panelRight + 0.01f);
        CHECK(v[quad * 4 + 2].y <= panelBottom + 0.01f);
    }
    // Small: the panel is a fraction of a 1280 x 720 picture.
    CHECK(panelRight < 0.4f * 1280.0f);
    CHECK(panelBottom < 0.5f * 720.0f);
}

TEST_CASE("a frame-time bar has the height of the frame time")
{
    StatsCollector collector;
    collector.addFrameTime(17.0); // half of the 34 ms the graph shows
    const OverlayFont font(overlayFontHeight(1.0f));
    OverlayBuilder builder;
    buildOverlay(builder, collector, {"0.1.0", "GPU", "NULL", "ON", {}}, font);

    // The only green rectangle is the bar (17 ms is the limit of "good"). Its height is half of the graph's height.
    const float graphHeight = std::round(font.lineHeight() * 2.5f);
    const auto& v = builder.vertices();
    int bars = 0;
    for (size_t quad = 0; quad < builder.quadCount(); ++quad) {
        const OverlayVertex& corner = v[quad * 4];
        if (corner.r == 90 && corner.g == 200 && corner.b == 100) {
            ++bars;
            CHECK(v[quad * 4 + 2].y - corner.y == doctest::Approx(graphHeight * 0.5f));
        }
    }
    CHECK(bars == 1);
}

TEST_CASE("the renderer draws the overlay as one extra 2D draw with its own pipeline")
{
    NullWorld world;
    StatsCollector collector;
    collector.addFrameTime(10.0);
    const OverlayInfo info{"0.1.0", "Null device", "NULL", "ON", {}};
    const OverlayFrame frame{&collector, &info};

    const size_t pipelinesBefore = world.device.stats().pipelines;
    world.renderer.drawFrame(world.scene);                       // no overlay
    CHECK(world.device.stats().draws == 3);
    CHECK(world.device.stats().pipelines == pipelinesBefore);    // nothing for the overlay was made

    const RenderStats stats = world.renderer.drawFrame(world.scene, &frame);
    CHECK(world.device.stats().draws == 3 + 3 + 1);              // three objects, and one draw for the overlay
    CHECK(world.device.stats().pipelines == pipelinesBefore + 1);
    CHECK(world.device.stats().blendedPipelines == 1);           // the overlay blends with the picture
    CHECK(stats.drawCalls == 3);                                 // the overlay is not counted among the scene's draws

    world.renderer.drawFrame(world.scene, &frame);               // the overlay's resources are made once
    CHECK(world.device.stats().pipelines == pipelinesBefore + 1);
}

TEST_CASE("the null backend checks vertex layouts")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    Rhi::PipelineDesc desc;
    desc.shader = "overlay";

    SUBCASE("a good layout") {
        desc.vertexLayout = {20, {{0, Rhi::VertexFormat::Float2, 0}, {1, Rhi::VertexFormat::Float2, 8}, {2, Rhi::VertexFormat::UByte4Norm, 16}}};
        CHECK_NOTHROW(static_cast<void>(device.createPipeline(desc)));
    }
    SUBCASE("an attribute that reaches past the vertex") {
        desc.vertexLayout = {16, {{0, Rhi::VertexFormat::Float4, 4}}};
        CHECK_THROWS_AS(static_cast<void>(device.createPipeline(desc)), std::invalid_argument);
    }
    SUBCASE("two attributes for the same input") {
        desc.vertexLayout = {16, {{0, Rhi::VertexFormat::Float2, 0}, {0, Rhi::VertexFormat::Float2, 8}}};
        CHECK_THROWS_AS(static_cast<void>(device.createPipeline(desc)), std::invalid_argument);
    }
    SUBCASE("a layout without a stride") {
        desc.vertexLayout = {0, {{0, Rhi::VertexFormat::Float2, 0}}};
        CHECK_THROWS_AS(static_cast<void>(device.createPipeline(desc)), std::invalid_argument);
    }
    SUBCASE("an empty layout is the mesh layout") {
        CHECK_NOTHROW(static_cast<void>(device.createPipeline(desc)));
    }
}

TEST_CASE("the overlay shaders are inside the library")
{
    for (const char* name : {"overlay.vert", "overlay.frag"}) {
        const std::vector<uint32_t> words = Rhi::Vulkan::embeddedSpirv(name);
        REQUIRE(words.size() > 5);
        CHECK(words[0] == 0x07230203u);
    }
}

// --- The list of controls --------------------------------------------------------------------------------------------

TEST_CASE("a control is written as its keys in brackets and what it does")
{
    CHECK(formatControl({"W A S D", "move"}) == "[W A S D] move");
    CHECK(formatControl({"F5", "save settings"}) == "[F5] save settings");
}

TEST_CASE("the window title gets the controls appended, and nothing without controls")
{
    CHECK(controlsTitleSuffix({}).empty());
    const std::vector<ControlHintEntry> entries{{"F3", "overlay"}, {"R", "new round"}};
    CHECK(controlsTitleSuffix(entries) == "  |  [F3] overlay  [R] new round");
}

TEST_CASE("the overlay's controls are wrapped to a width, and an entry is never split")
{
    const std::vector<ControlHintEntry> entries{{"F3", "overlay"}, {"W A S D", "move"}, {"R", "new round"}, {"Esc", "quit"}, {"F5", "save settings"}};

    const std::vector<std::string> wide = controlsLines(entries, 200);
    REQUIRE(wide.size() == 1);
    CHECK(wide[0] == "[F3] overlay  [W A S D] move  [R] new round  [Esc] quit  [F5] save settings");

    const std::vector<std::string> narrow = controlsLines(entries, 30);
    REQUIRE(narrow.size() >= 3);
    for (const std::string& line : narrow) {
        CHECK(line.size() <= 30);
        CHECK(line.front() == '['); // every line starts with a whole entry
        CHECK(line.find(']') != std::string::npos);     // and holds at least one complete entry
    }
    // Nothing was lost or changed: the lines, put back together, hold every entry.
    std::string joined;
    for (const std::string& line : narrow) joined += line + "  ";
    for (const ControlHintEntry& entry : entries) CHECK(joined.find(formatControl(entry)) != std::string::npos);

    CHECK(controlsLines({}, 40).empty());
    // An entry longer than the width still gets a line of its own.
    CHECK(controlsLines({{"Space", "a description much longer than the width"}}, 10).size() == 1);
}

TEST_CASE("the overlay panel grows to hold the controls, in their own colour")
{
    StatsCollector collector;
    collector.addFrameTime(10.0);
    const OverlayFont font(overlayFontHeight(1.0f));

    OverlayBuilder without;
    buildOverlay(without, collector, {"0.1.0", "GPU", "NULL", "ON", {}}, font);
    OverlayBuilder with;
    buildOverlay(with, collector, {"0.1.0", "GPU", "NULL", "ON", {"[F3] overlay  [R] new round", "[Esc] quit"}}, font);

    CHECK(with.quadCount() > without.quadCount());
    CHECK(with.vertices()[2].y > without.vertices()[2].y + 2.0f * font.lineHeight()); // the panel (the first rectangle) is taller

    int controlsLetters = 0;
    for (const OverlayVertex& vertex : with.vertices()) {
        if (vertex.r == 150 && vertex.g == 190 && vertex.b == 230) ++controlsLetters; // the colour of the controls
    }
    CHECK(controlsLetters > 4 * 20); // four corners for each of the letters
}

// --- Anti-aliasing (MSAA) ---------------------------------------------------------------------------------------------

TEST_CASE("targets are made with a sample count, and only real ones are accepted")
{
    Rhi::Null::NullDevice device;
    CHECK(device.sampleCounts() == (1u | 2u | 4u | 8u));
    CHECK(device.createOffscreenTarget({16, 16})->samples() == 1);
    CHECK(device.createOffscreenTarget({16, 16}, 4)->samples() == 4);
    CHECK_THROWS_AS(static_cast<void>(device.createOffscreenTarget({16, 16}, 3)), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(device.createOffscreenTarget({16, 16}, 16)), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(device.createOffscreenTarget({16, 16}, 0)), std::invalid_argument);

    const Rhi::NativeWindow window{nullptr, []() { return Rhi::Extent{640, 360}; }};
    auto target = device.createWindowTarget(window);
    CHECK(target->samples() == 1);
    target->setSamples(8);
    CHECK(target->samples() == 8);
    CHECK_THROWS_AS(target->setSamples(5), std::invalid_argument);
    CHECK(target->samples() == 8); // a refused change leaves it as it was
}

TEST_CASE("a pipeline must have the sample count of the target it draws into")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16}, 4);

    Rhi::PipelineDesc matching;
    matching.shader = "mesh";
    matching.samples = 4;
    const auto fourSamples = device.createPipeline(matching);
    Rhi::PipelineDesc other = matching;
    other.samples = 1;
    const auto oneSample = device.createPipeline(other);
    CHECK_THROWS_AS(static_cast<void>(device.createPipeline([&] { Rhi::PipelineDesc bad = matching; bad.samples = 3; return bad; }())),
                    std::invalid_argument);

    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering({});
    CHECK_NOTHROW(commands->setPipeline(*fourSamples));
    CHECK_THROWS_WITH_AS(commands->setPipeline(*oneSample), doctest::Contains("the target has 4"), std::logic_error);
    commands->endRendering();
    target->endFrame();
    CHECK(nullDevice.stats().lastTargetSamples == 4);
}

TEST_CASE("the renderer makes its pipelines again when the target's anti-aliasing changes")
{
    Rhi::Null::NullDevice device;
    const Rhi::NativeWindow window{nullptr, []() { return Rhi::Extent{640, 360}; }};
    auto target = device.createWindowTarget(window);
    AssetsImpl assets(device);
    ScriptRegistryImpl registry;
    SceneImpl scene(assets, registry);
    scene.setMesh(scene.createEntity("Box"), assets.cube());
    Renderer renderer(device, *target, assets);

    CHECK_NOTHROW(renderer.drawFrame(scene));
    const size_t pipelines = device.stats().pipelines;
    renderer.drawFrame(scene);
    CHECK(device.stats().pipelines == pipelines); // nothing is made again while nothing changes

    target->setSamples(4);
    CHECK_NOTHROW(renderer.drawFrame(scene));     // would throw if the pipeline still had one sample
    CHECK(device.stats().pipelines == pipelines + 1);
    CHECK(device.stats().lastTargetSamples == 4);

    // The overlay's pipeline follows too.
    StatsCollector collector;
    collector.addFrameTime(10.0);
    const OverlayInfo info{"0.1.0", "Null", "NULL", "ON", {}};
    const OverlayFrame frame{&collector, &info};
    CHECK_NOTHROW(renderer.drawFrame(scene, &frame));
    target->setSamples(2);
    CHECK_NOTHROW(renderer.drawFrame(scene, &frame)); // both pipelines are made for 2 samples
}

TEST_CASE("anti-aliasing is limited to a count the machine supports")
{
    Capabilities capabilities = windowCapabilities();
    capabilities.msaaSamples = 1 | 2 | 4;           // no 8

    EngineSettings wanted;
    wanted.graphics.anisotropy = 8.0f;              // keep the other limits out of this test
    const auto clamped = [&](int msaa, bool* adjusted) {
        wanted.graphics.msaa = msaa;
        return clampSettings(wanted, capabilities, adjusted).graphics.msaa;
    };
    bool adjusted = true;
    CHECK(clamped(4, &adjusted) == 4);
    CHECK_FALSE(adjusted);
    CHECK(clamped(8, &adjusted) == 4);              // the highest there is
    CHECK(adjusted);
    CHECK(clamped(3, &adjusted) == 2);              // not a power of two: the count below
    CHECK(clamped(100, &adjusted) == 4);
    CHECK(clamped(0, &adjusted) == 1);
    CHECK(clamped(-5, &adjusted) == 1);
    capabilities.msaaSamples = 1;                   // a machine that cannot anti-alias
    CHECK(clamped(4, &adjusted) == 1);
}

TEST_CASE("nextMsaaSamples cycles through the supported counts")
{
    Capabilities capabilities;
    capabilities.msaaSamples = 1 | 2 | 4 | 8;
    CHECK(nextMsaaSamples(capabilities, 1) == 2);
    CHECK(nextMsaaSamples(capabilities, 2) == 4);
    CHECK(nextMsaaSamples(capabilities, 4) == 8);
    CHECK(nextMsaaSamples(capabilities, 8) == 1);

    capabilities.msaaSamples = 1 | 4;               // 2 and 8 are not offered
    CHECK(nextMsaaSamples(capabilities, 1) == 4);
    CHECK(nextMsaaSamples(capabilities, 4) == 1);

    capabilities.msaaSamples = 1;
    CHECK(nextMsaaSamples(capabilities, 1) == 1);

    CHECK(capabilities.supportsMsaa(1));
    CHECK_FALSE(capabilities.supportsMsaa(4));
    CHECK_FALSE(capabilities.supportsMsaa(3));      // not a count at all
    CHECK_FALSE(capabilities.supportsMsaa(0));
}

TEST_CASE("the anti-aliasing setting survives a file, and a wrong type keeps the old value")
{
    EngineSettings original;
    original.graphics.msaa = 4;
    const auto path = settingsPath("lens_settings_msaa.json");
    saveSettingsFile(path, original);
    EngineSettings loaded;
    loadSettingsFile(path, loaded);
    CHECK(loaded.graphics.msaa == 4);

    std::ofstream(path) << R"({ "graphics": { "msaa": "lots" } })";
    EngineSettings keeps;
    keeps.graphics.msaa = 2;
    loadSettingsFile(path, keeps);
    std::filesystem::remove(path);
    CHECK(keeps.graphics.msaa == 2);
}

// --- Lights -------------------------------------------------------------------------------------------------------------

namespace {

    Entity addPointLight(SceneImpl& scene, const Vec3& position, const PointLight& light)
    {
        const Entity entity = scene.createEntity("Lamp");
        scene.transform(entity).position = position;
        scene.setPointLight(entity, light);
        return entity;
    }

} // namespace

TEST_CASE("a scene without lights is lit by the default sun and the default ambient light")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    ScriptRegistryImpl registry;
    SceneImpl scene(assets, registry);

    const FrameLights lights = gatherLights(scene, Vec3{0.0f, 0.0f, 0.0f});
    CHECK(lights.pointLightCount == 0);
    CHECK(length(lights.lightDirection.xyz()) == doctest::Approx(1.0f));
    CHECK(lights.lightDirection.y < 0.0f);                       // it shines downwards
    CHECK(lights.lightColor.x == doctest::Approx(0.75f));         // white at the default intensity
    CHECK(lights.lightColor.y == doctest::Approx(0.75f));
    CHECK(lights.ambient.x == doctest::Approx(0.25f));            // 0.25 + 0.75 is the full brightness of the old fixed lighting
}

TEST_CASE("the directional light and the ambient light of the scene are what the shader gets")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    ScriptRegistryImpl registry;
    SceneImpl scene(assets, registry);

    const Entity sun = scene.createEntity("Sun");
    scene.setLight(sun, DirectionalLight{{0.0f, -2.0f, 0.0f}, Color{1.0f, 0.5f, 0.25f}, 2.0f});
    scene.setAmbient({0.1f, 0.2f, 0.3f});

    const FrameLights lights = gatherLights(scene, Vec3{0.0f, 0.0f, 0.0f});
    CHECK(lights.lightDirection.y == doctest::Approx(-1.0f));    // normalized
    CHECK(lights.lightColor.x == doctest::Approx(2.0f));         // colour times intensity
    CHECK(lights.lightColor.y == doctest::Approx(1.0f));
    CHECK(lights.lightColor.z == doctest::Approx(0.5f));
    CHECK(lights.ambient.z == doctest::Approx(0.3f));
}

TEST_CASE("point lights are collected with their position, reach and colour times intensity")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    ScriptRegistryImpl registry;
    SceneImpl scene(assets, registry);
    addPointLight(scene, {1.0f, 2.0f, 3.0f}, PointLight{Color{1.0f, 0.5f, 0.0f}, 3.0f, 7.0f});

    const FrameLights lights = gatherLights(scene, Vec3{0.0f, 0.0f, 0.0f});
    REQUIRE(lights.pointLightCount == 1);
    const GpuPointLight& lamp = lights.pointLights[0];
    CHECK(lamp.positionRadius.x == doctest::Approx(1.0f));
    CHECK(lamp.positionRadius.y == doctest::Approx(2.0f));
    CHECK(lamp.positionRadius.z == doctest::Approx(3.0f));
    CHECK(lamp.positionRadius.w == doctest::Approx(7.0f));        // the reach
    CHECK(lamp.colorIntensity.x == doctest::Approx(3.0f));        // 1.0 * 3
    CHECK(lamp.colorIntensity.y == doctest::Approx(1.5f));        // 0.5 * 3
    CHECK(lamp.colorIntensity.z == doctest::Approx(0.0f));
}

TEST_CASE("lights that change nothing are left out")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    ScriptRegistryImpl registry;
    SceneImpl scene(assets, registry);
    addPointLight(scene, {0, 0, 0}, PointLight{Color{1, 1, 1}, 0.0f, 5.0f});   // no brightness
    addPointLight(scene, {1, 0, 0}, PointLight{Color{1, 1, 1}, 5.0f, 0.0f});   // no reach
    addPointLight(scene, {2, 0, 0}, PointLight{Color{1, 1, 1}, -1.0f, 5.0f});  // negative
    CHECK(gatherLights(scene, Vec3{0, 0, 0}).pointLightCount == 0);
    addPointLight(scene, {3, 0, 0}, PointLight{Color{1, 1, 1}, 1.0f, 5.0f});
    CHECK(gatherLights(scene, Vec3{0, 0, 0}).pointLightCount == 1);
}

TEST_CASE("only the point lights nearest to the camera are used, nearest first, and the choice is stable")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    ScriptRegistryImpl registry;
    SceneImpl scene(assets, registry);

    // 20 lights in a row at x = 0, 1, 2 ... 19. The camera is at x = 0: the 16 nearest are x = 0 .. 15.
    for (int i = 19; i >= 0; --i) { // created in reverse, so creation order is not distance order
        addPointLight(scene, {static_cast<float>(i), 0.0f, 0.0f}, PointLight{Color{1, 1, 1}, 1.0f, 100.0f});
    }
    const FrameLights lights = gatherLights(scene, Vec3{0.0f, 0.0f, 0.0f});
    REQUIRE(lights.pointLightCount == maxPointLights);
    for (uint32_t i = 0; i < maxPointLights; ++i) {
        CHECK(lights.pointLights[i].positionRadius.x == doctest::Approx(static_cast<float>(i)));
    }

    // From the other end the nearest ones are the other ones.
    const FrameLights other = gatherLights(scene, Vec3{100.0f, 0.0f, 0.0f});
    CHECK(other.pointLights[0].positionRadius.x == doctest::Approx(19.0f));
    CHECK(other.pointLights[15].positionRadius.x == doctest::Approx(4.0f));

    // Two lights at the same distance: always the same order (by entity).
    Rhi::Null::NullDevice device2;
    AssetsImpl assets2(device2);
    SceneImpl twins(assets2, registry);
    addPointLight(twins, {5.0f, 0.0f, 0.0f}, PointLight{Color{1, 0, 0}, 1.0f, 10.0f});
    addPointLight(twins, {-5.0f, 0.0f, 0.0f}, PointLight{Color{0, 0, 1}, 1.0f, 10.0f});
    const FrameLights a = gatherLights(twins, Vec3{0, 0, 0});
    const FrameLights b = gatherLights(twins, Vec3{0, 0, 0});
    CHECK(a.pointLights[0].colorIntensity.x == doctest::Approx(1.0f)); // the first entity (red) first
    CHECK(a.pointLights[0].colorIntensity.x == b.pointLights[0].colorIntensity.x);
}

TEST_CASE("the frame uniforms have the size and layout the shader expects")
{
    CHECK(sizeof(FrameUniforms) == 192 + 32 * 16);
    CHECK(maxPointLights == 16);
    CHECK(offsetof(FrameUniforms, pointLights) == 192);
}

TEST_CASE("the renderer draws a scene with lights as it draws one without")
{
    NullWorld world;
    addPointLight(world.scene, {0.0f, 1.0f, 0.0f}, PointLight{});
    world.scene.setAmbient({0.5f, 0.5f, 0.5f});
    const RenderStats stats = world.renderer.drawFrame(world.scene);
    CHECK(stats.drawCalls == 3); // the three objects; the lamp is an entity with a place and a light but no mesh, so it is not drawn
}

TEST_CASE("scene files can set the sun's colour and intensity, point lights and the ambient light")
{
    const auto write = [](const std::string& name, const std::string& json) {
        const auto path = std::filesystem::temp_directory_path() / name;
        std::ofstream(path) << json;
        return path;
    };
    World world;

    SUBCASE("everything") {
        const auto path = write("lens_light_scene.json", R"({
            "ambient": [0.1, 0.2, 0.3],
            "entities": [
                { "name": "Sun", "light": { "direction": [0, -1, 0], "color": [1, 0.5, 0.25], "intensity": 2 } },
                { "name": "Lamp", "transform": { "position": [1, 2, 3] }, "pointLight": { "color": [1, 0, 0], "intensity": 6, "radius": 9 } },
                { "name": "Default lamp", "pointLight": {} }
            ]
        })");
        loadSceneFile(path, world.scene, world.assets, world.registry);
        std::filesystem::remove(path);

        CHECK(world.scene.ambient().b == doctest::Approx(0.3f));
        const DirectionalLight sun = world.scene.light(world.scene.find("Sun"));
        CHECK(sun.color.g == doctest::Approx(0.5f));
        CHECK(sun.intensity == doctest::Approx(2.0f));
        const PointLight lamp = world.scene.pointLight(world.scene.find("Lamp"));
        CHECK(lamp.color.r == doctest::Approx(1.0f));
        CHECK(lamp.intensity == doctest::Approx(6.0f));
        CHECK(lamp.radius == doctest::Approx(9.0f));
        const PointLight defaults = world.scene.pointLight(world.scene.find("Default lamp"));
        CHECK(defaults.intensity == doctest::Approx(PointLight{}.intensity)); // what the file leaves out keeps its default
    }
    SUBCASE("mistakes name the file and the problem") {
        const auto check = [&](const std::string& entity, const std::string& expected) {
            const auto path = write("lens_light_bad.json", R"({ "entities": [ )" + entity + " ] }");
            CHECK_THROWS_WITH_AS(static_cast<void>(loadSceneFile(path, world.scene, world.assets, world.registry)),
                                 doctest::Contains(expected.c_str()), std::runtime_error);
            std::filesystem::remove(path);
        };
        check(R"({ "light": { "color": [1, 2] } })", "light color must be [red, green, blue]");
        check(R"({ "pointLight": { "color": "red" } })", "pointLight color must be [red, green, blue]");
        check(R"({ "pointLight": { "intensity": -1 } })", "pointLight intensity must not be negative");
        check(R"({ "pointLight": { "radius": 0 } })", "pointLight radius must be more than 0");
        check(R"({ "light": { "intensity": -0.5 } })", "light intensity must not be negative");
    }
}

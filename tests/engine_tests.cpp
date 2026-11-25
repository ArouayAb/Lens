#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include <cmath>
#include <lens/common/Geometry.hpp>
#include <lens/engine/Camera.hpp>
#include <lens/engine/Assets.hpp>
#include <lens/engine/SceneLoader.hpp>
#include <lens/engine/ScriptRegistry.hpp>
#include <lens/engine/Renderer.hpp>
#include <lens/engine/Scene.hpp>
#include <lens/rhi/null/NullDevice.hpp>

using namespace Lens;

TEST_CASE("a cube has 24 vertices, 12 triangles and unit normals")
{
    const MeshData cube = makeCube(2.0f);
    CHECK(cube.vertices.size() == 24);
    CHECK(cube.indices.size() == 36);
    for (uint32_t index : cube.indices) {
        CHECK(index < cube.vertices.size());
    }
    for (const Vertex& vertex : cube.vertices) {
        CHECK(glm::length(vertex.normal) == doctest::Approx(1.0f));
        // Every corner of a cube of size 2 lies at +-1 on all axes.
        CHECK(std::abs(vertex.position.x) == doctest::Approx(1.0f));
        CHECK(std::abs(vertex.position.y) == doctest::Approx(1.0f));
        CHECK(std::abs(vertex.position.z) == doctest::Approx(1.0f));
    }
}

TEST_CASE("the checkerboard marks its top-left cell red")
{
    const ImageData image = makeCheckerboard(64, 8);
    REQUIRE(image.pixels.size() == 64u * 64u * 4u);
    CHECK(image.pixels[0] == 220); // red channel of the first pixel
    CHECK(image.pixels[1] == 40);
    const size_t secondCell = 8 * 4; // 8 pixels to the right
    CHECK(image.pixels[secondCell + 0] != 220);
}

TEST_CASE("the camera's projection keeps proportions when the aspect ratio changes")
{
    const Engine::Camera camera;
    const glm::mat4 square = camera.projection(1.0f);
    const glm::mat4 wide = camera.projection(2.0f);

    // A wider image squeezes X by the aspect ratio and leaves Y alone.
    CHECK(wide[0][0] == doctest::Approx(square[0][0] / 2.0f));
    CHECK(wide[1][1] == doctest::Approx(square[1][1]));
    // Vulkan's clip space has Y pointing down, so the projection flips it.
    CHECK(square[1][1] < 0.0f);
}

namespace {

    // Loads the demo scene file into a scene.
    void loadDemo(Engine::Scene& scene, Engine::Assets& assets)
    {
        Engine::ScriptRegistry registry;
        Engine::registerBuiltinScripts(registry);
        Engine::loadScene(LENS_RESOURCE_DIR "/scenes/demo.json", scene, assets, registry);
    }

    // Everything a renderer test needs: a null device, an offscreen target, assets, the demo scene and a renderer.
    // Members are destroyed in reverse order, so the renderer goes first and the device last.
    struct NullWorld {
        Rhi::Null::NullDevice device;
        std::unique_ptr<Rhi::OffscreenTarget> target = device.createOffscreenTarget({640, 360});
        Engine::Assets assets{device};
        Engine::Scene scene;
        Engine::Renderer renderer{device, *target, assets};

        NullWorld() { loadDemo(scene, assets); }
    };

} // namespace

TEST_CASE("the renderer creates its resources once and draws the whole scene every frame")
{
    NullWorld world;

    const Rhi::Null::NullStats created = world.device.stats();
    CHECK(created.pipelines == 1);
    CHECK(created.textures == 2);          // the default material's white pixel and the demo's checkerboard
    CHECK(created.bindGroupLayouts == 2);  // frame uniforms and materials
    CHECK(created.bindGroups == 4);        // two materials plus one per frame in flight
    CHECK(created.buffers == 4);           // cube vertices and indices, plus one uniform buffer per frame in flight

    for (int i = 0; i < 3; ++i) {
        world.renderer.drawFrame(world.scene);
    }

    const Rhi::Null::NullStats drawn = world.device.stats();
    CHECK(drawn.frames == 3);
    CHECK(drawn.renderPasses == 3);
    CHECK(drawn.draws == 9);               // three objects per frame
    CHECK(drawn.indices == 9u * 36u);
    CHECK(drawn.bindGroupBinds == 6);      // the frame group, and the material once (all objects share it)
    CHECK(drawn.pushConstantBytes == 9u * 64u); // one model matrix per object
    // Nothing new is created while drawing.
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
    Engine::Assets assets(device);
    Engine::Scene scene;
    loadDemo(scene, assets);
    Engine::Renderer renderer(device, *target, assets);

    windowSize = {0, 0}; // minimized
    renderer.drawFrame(scene);
    CHECK(device.stats().frames == 0);

    windowSize = {1024, 576}; // restored at a different size
    renderer.drawFrame(scene);
    CHECK(device.stats().frames == 1);
    CHECK(target->extent() == Rhi::Extent{1024, 576});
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
        const Rhi::BindGroupEntry entry{0, buffer.get(), nullptr}; // a buffer where a texture is expected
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
    CHECK(image.pixels[0] == 5);   // 0.02 * 255, rounded
    CHECK(image.pixels[2] == 13);  // 0.05 * 255, rounded
    CHECK(image.pixels[3] == 255);
}

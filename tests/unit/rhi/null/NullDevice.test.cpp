// Tests of NullDevice: a backend that does no GPU work.
#include <doctest/doctest.h>

#include "fixtures/NullWorld.hpp"
#include "rhi/null/NullDevice.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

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

TEST_CASE("the null backend supports every sample count, and render textures accept only real ones")
{
    Rhi::Null::NullDevice device;
    CHECK(device.sampleCounts() == (1u | 2u | 4u | 8u));
    for (const uint32_t samples : {1u, 2u, 4u, 8u}) {
        Rhi::RenderTextureDesc desc;
        desc.extent = {16, 16};
        desc.samples = samples;
        CHECK(device.createRenderTexture(desc)->samples() == samples);
    }
    for (const uint32_t samples : {0u, 3u, 5u, 16u}) {
        Rhi::RenderTextureDesc desc;
        desc.extent = {16, 16};
        desc.samples = samples;
        CHECK_THROWS_AS(static_cast<void>(device.createRenderTexture(desc)), std::invalid_argument);
    }
}

TEST_CASE("a pipeline must have the sample count of the render texture it draws into")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::RenderTextureDesc textureDesc;
    textureDesc.extent = {16, 16};
    textureDesc.samples = 4;
    const auto texture = device.createRenderTexture(textureDesc);

    Rhi::PipelineDesc matching;
    matching.shader = "mesh";
    matching.colorFormat = Rhi::Format::Rgba16Float;
    matching.samples = 4;
    const auto fourSamples = device.createPipeline(matching);
    Rhi::PipelineDesc other = matching;
    other.samples = 1;
    const auto oneSample = device.createPipeline(other);
    CHECK_THROWS_AS(static_cast<void>(device.createPipeline([&] { Rhi::PipelineDesc bad = matching; bad.samples = 3; return bad; }())),
                    std::invalid_argument);

    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering(*texture, {});
    CHECK_NOTHROW(commands->setPipeline(*fourSamples));
    CHECK_THROWS_WITH_AS(commands->setPipeline(*oneSample), doctest::Contains("the target has 4"), std::logic_error);
    commands->endRendering();
    // The frame's own target is not anti-aliased: its passes need pipelines of one sample.
    commands->beginRendering({});
    CHECK_NOTHROW(commands->setPipeline(*oneSample));
    CHECK_THROWS_WITH_AS(commands->setPipeline(*fourSamples), doctest::Contains("the target has 1"), std::logic_error);
    commands->endRendering();
    target->endFrame();
    CHECK(nullDevice.stats().lastRenderTextureSamples == 4);
}

TEST_CASE("regions must begin with a name and be balanced, and the null backend checks it")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});

    SUBCASE("an unbalanced frame") {
        Rhi::CommandList* commands = target->beginFrame();
        REQUIRE(commands != nullptr);
        commands->beginRegion("Frame");
        CHECK_THROWS_WITH_AS(target->endFrame(), doctest::Contains("not ended"), std::logic_error);
    }
    SUBCASE("an end without a begin") {
        Rhi::CommandList* commands = target->beginFrame();
        REQUIRE(commands != nullptr);
        CHECK_THROWS_AS(commands->endRegion(), std::logic_error);
        target->endFrame();
    }
    SUBCASE("a region without a name") {
        Rhi::CommandList* commands = target->beginFrame();
        REQUIRE(commands != nullptr);
        CHECK_THROWS_AS(commands->beginRegion(""), std::invalid_argument);
        CHECK_THROWS_AS(commands->beginRegion(nullptr), std::invalid_argument);
        target->endFrame();
    }
    SUBCASE("nested regions are reported in the order they began") {
        Rhi::CommandList* commands = target->beginFrame();
        REQUIRE(commands != nullptr);
        commands->beginRegion("Outer");
        commands->beginRegion("Inner");
        commands->endRegion();
        commands->beginRegion("Second");
        commands->endRegion();
        commands->endRegion();
        target->endFrame();
        REQUIRE(target->gpuTimings().size() == 3);
        CHECK(target->gpuTimings()[0].name == "Outer");
        CHECK(target->gpuTimings()[1].name == "Inner");
        CHECK(target->gpuTimings()[2].name == "Second");
        CHECK(nullDevice.stats().regions == 3);
    }
}

TEST_CASE("lines and unindexed draws are checked by the null backend")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::PipelineDesc desc;
    desc.shader = "debug";
    desc.topology = Rhi::Topology::Lines;
    desc.depthWrite = false;
    const auto pipeline = device.createPipeline(desc);
    const auto vertices = device.createBuffer({1024, Rhi::BufferUsage::Vertex, Rhi::MemoryKind::CpuWritable});

    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    CHECK_THROWS_AS(commands->draw(2), std::logic_error);        // outside beginRendering
    commands->beginRendering({});
    CHECK_THROWS_AS(commands->draw(2), std::logic_error);        // no pipeline yet
    commands->setPipeline(*pipeline);
    CHECK_THROWS_WITH_AS(commands->draw(2), doctest::Contains("vertex buffer"), std::logic_error);
    commands->setVertexBuffer(*vertices);
    CHECK_NOTHROW(commands->draw(2));
    commands->endRendering();
    target->endFrame();
}

namespace {

    // A pipeline that draws into a render texture of these formats and this many samples.
    std::unique_ptr<Rhi::Pipeline> pipelineFor(Rhi::Device& device, Rhi::Format color, Rhi::Format depth, uint32_t samples)
    {
        Rhi::PipelineDesc desc;
        desc.shader = "mesh";
        desc.colorFormat = color;
        desc.depthFormat = depth;
        desc.samples = samples;
        return device.createPipeline(desc);
    }

} // namespace

TEST_CASE("a render texture knows what it is, and the device counts it and its memory")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    const size_t before = nullDevice.stats().bytesInUse;
    {
        Rhi::RenderTextureDesc desc;
        desc.extent = {64, 32};
        desc.depthFormat = Rhi::Format::Depth32Float;
        desc.samples = 4;
        const auto texture = device.createRenderTexture(desc);
        CHECK(texture->extent() == Rhi::Extent{64, 32});
        CHECK(texture->colorFormat() == Rhi::Format::Rgba16Float);
        CHECK(texture->depthFormat() == Rhi::Format::Depth32Float);
        CHECK(texture->samples() == 4);
        CHECK(texture->mipLevels() == 1);
        CHECK(nullDevice.stats().renderTextures == 1);
        // 64x32 pixels: 8 bytes of colour, 4 samples of 8 bytes, and 4 samples of 4 bytes of depth.
        CHECK(nullDevice.stats().bytesInUse - before == 64u * 32u * (8u + 4u * 8u + 4u * 4u));
    }
    CHECK(nullDevice.stats().bytesInUse == before); // gone with the texture
}

TEST_CASE("a render texture needs a size, formats it can have, and a real sample count")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    const auto make = [&](auto change) {
        Rhi::RenderTextureDesc desc;
        desc.extent = {16, 16};
        change(desc);
        return device.createRenderTexture(desc);
    };
    CHECK_NOTHROW(static_cast<void>(make([](Rhi::RenderTextureDesc&) {})));
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.extent = {0, 16}; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.extent = {16, 0}; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.colorFormat = Rhi::Format::Depth32Float; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.colorFormat = Rhi::Format::Undefined; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.depthFormat = Rhi::Format::Rgba8Srgb; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.samples = 3; })), std::invalid_argument);
    for (const Rhi::Format format : {Rhi::Format::Rgba16Float, Rhi::Format::Rgba8Unorm, Rhi::Format::Rgba8Srgb}) {
        CHECK_NOTHROW(static_cast<void>(make([&](Rhi::RenderTextureDesc& d) { d.colorFormat = format; })));
    }
}

TEST_CASE("a pass draws into a render texture, and a later pass reads it")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::RenderTextureDesc desc;
    desc.extent = {16, 16};
    const auto texture = device.createRenderTexture(desc);
    const auto layout = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
    const Rhi::BindGroupEntry entry{0, nullptr, texture.get()};
    const auto group = device.createBindGroup(*layout, {&entry, 1});
    const auto scenePipeline = pipelineFor(device, Rhi::Format::Rgba16Float, Rhi::Format::Undefined, 1);
    const auto screenPipeline = pipelineFor(device, Rhi::Format::Rgba8Srgb, Rhi::Format::Depth32Float, 1);

    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering(*texture, {});
    CHECK_NOTHROW(commands->setPipeline(*scenePipeline));
    commands->endRendering();
    commands->beginRendering({});
    CHECK_NOTHROW(commands->setPipeline(*screenPipeline));
    CHECK_NOTHROW(commands->setBindGroup(0, *group)); // the texture was drawn into by an earlier pass
    commands->endRendering();
    target->endFrame();

    CHECK(nullDevice.stats().renderPasses == 2);
    CHECK(nullDevice.stats().renderTexturePasses == 1);

    // In the next frame the texture is still readable, and can be drawn into again.
    commands = target->beginFrame();
    commands->beginRendering({});
    commands->setPipeline(*screenPipeline);
    CHECK_NOTHROW(commands->setBindGroup(0, *group));
    commands->endRendering();
    target->endFrame();
}

TEST_CASE("the null backend refuses to read a render texture while it is drawn into, or before it was drawn into")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::RenderTextureDesc desc;
    desc.extent = {16, 16};
    const auto texture = device.createRenderTexture(desc);
    const auto layout = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
    const Rhi::BindGroupEntry entry{0, nullptr, texture.get()};
    const auto group = device.createBindGroup(*layout, {&entry, 1});
    const auto pipeline = pipelineFor(device, Rhi::Format::Rgba16Float, Rhi::Format::Undefined, 1);

    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);

    commands->beginRendering({});
    commands->setPipeline(*pipeline);
    CHECK_THROWS_WITH_AS(commands->setBindGroup(0, *group), doctest::Contains("before anything was drawn into it"), std::logic_error);
    commands->endRendering();

    commands->beginRendering(*texture, {});
    commands->setPipeline(*pipeline);
    CHECK_THROWS_WITH_AS(commands->setBindGroup(0, *group), doctest::Contains("in the pass that draws into it"), std::logic_error);
    commands->endRendering();
    target->endFrame();
}

TEST_CASE("a bind group that holds a render texture that was destroyed cannot be used")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::RenderTextureDesc desc;
    desc.extent = {16, 16};
    auto texture = device.createRenderTexture(desc);
    const auto layout = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
    const Rhi::BindGroupEntry entry{0, nullptr, texture.get()};
    const auto group = device.createBindGroup(*layout, {&entry, 1});
    const auto pipeline = pipelineFor(device, Rhi::Format::Rgba16Float, Rhi::Format::Undefined, 1);

    Rhi::CommandList* commands = target->beginFrame();
    commands->beginRendering(*texture, {});
    commands->endRendering();
    texture.reset();
    commands->beginRendering({});
    commands->setPipeline(*pipeline);
    CHECK_THROWS_WITH_AS(commands->setBindGroup(0, *group), doctest::Contains("no longer exists"), std::logic_error);
    commands->endRendering();
    target->endFrame();
}

TEST_CASE("a pipeline must match the render texture it draws into: formats and samples")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::RenderTextureDesc desc;
    desc.extent = {16, 16};
    desc.depthFormat = Rhi::Format::Depth32Float;
    desc.samples = 4;
    const auto texture = device.createRenderTexture(desc);

    const auto matching = pipelineFor(device, Rhi::Format::Rgba16Float, Rhi::Format::Depth32Float, 4);
    const auto wrongColor = pipelineFor(device, Rhi::Format::Rgba8Srgb, Rhi::Format::Depth32Float, 4);
    const auto wrongDepth = pipelineFor(device, Rhi::Format::Rgba16Float, Rhi::Format::Undefined, 4);
    const auto wrongSamples = pipelineFor(device, Rhi::Format::Rgba16Float, Rhi::Format::Depth32Float, 1);

    Rhi::CommandList* commands = target->beginFrame();
    commands->beginRendering(*texture, {});
    CHECK_NOTHROW(commands->setPipeline(*matching));
    CHECK_THROWS_WITH_AS(commands->setPipeline(*wrongColor), doctest::Contains("colour format"), std::logic_error);
    CHECK_THROWS_WITH_AS(commands->setPipeline(*wrongDepth), doctest::Contains("depth format"), std::logic_error);
    CHECK_THROWS_WITH_AS(commands->setPipeline(*wrongSamples), doctest::Contains("the target has 4"), std::logic_error);
    commands->endRendering();
    target->endFrame();
}

TEST_CASE("passes cannot be nested, and a pass into a texture ends like any other")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::RenderTextureDesc desc;
    desc.extent = {16, 16};
    const auto texture = device.createRenderTexture(desc);

    Rhi::CommandList* commands = target->beginFrame();
    commands->beginRendering(*texture, {});
    CHECK_THROWS_AS(commands->beginRendering(*texture, {}), std::logic_error);
    CHECK_THROWS_AS(commands->beginRendering({}), std::logic_error);
    commands->endRendering();
    CHECK_THROWS_AS(commands->endRendering(), std::logic_error);
    target->endFrame();
}

TEST_CASE("a depth texture has only depth, is drawn into with a pipeline that has no colour, and is read like any texture")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::RenderTextureDesc desc;
    desc.extent = {32, 32};
    desc.colorFormat = Rhi::Format::Undefined;
    desc.depthFormat = Rhi::Format::Depth32Float;
    const size_t before = nullDevice.stats().bytesInUse;
    const auto shadowMap = device.createRenderTexture(desc);
    CHECK(shadowMap->colorFormat() == Rhi::Format::Undefined);
    CHECK(nullDevice.stats().bytesInUse - before == 32u * 32u * 4u); // depth only

    const auto layout = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
    const Rhi::BindGroupEntry entry{0, nullptr, shadowMap.get()};
    const auto group = device.createBindGroup(*layout, {&entry, 1});
    const auto depthPipeline = pipelineFor(device, Rhi::Format::Undefined, Rhi::Format::Depth32Float, 1);
    const auto screenPipeline = pipelineFor(device, Rhi::Format::Rgba8Srgb, Rhi::Format::Depth32Float, 1);

    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering(*shadowMap, {});
    CHECK_NOTHROW(commands->setPipeline(*depthPipeline));
    CHECK_THROWS_WITH_AS(commands->setPipeline(*screenPipeline), doctest::Contains("colour format"), std::logic_error); // one that writes colour does not fit
    commands->endRendering();
    commands->beginRendering({});
    commands->setPipeline(*screenPipeline);
    CHECK_NOTHROW(commands->setBindGroup(0, *group));
    commands->endRendering();
    target->endFrame();
}

TEST_CASE("a depth texture needs a depth format and one sample")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    Rhi::RenderTextureDesc desc;
    desc.extent = {16, 16};
    desc.colorFormat = Rhi::Format::Undefined;
    CHECK_THROWS_AS(static_cast<void>(device.createRenderTexture(desc)), std::invalid_argument); // no depth format: nothing at all
    desc.depthFormat = Rhi::Format::Depth32Float;
    CHECK_NOTHROW(static_cast<void>(device.createRenderTexture(desc)));
    desc.samples = 4;
    CHECK_THROWS_AS(static_cast<void>(device.createRenderTexture(desc)), std::invalid_argument); // the depth cannot be averaged
}

TEST_CASE("a cube texture has six faces and mip levels, each drawn into by a pass of its own, and is readable once all of them were")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::RenderTextureDesc desc;
    desc.extent = {8, 8};
    desc.cube = true;
    desc.mipLevels = 2;
    const size_t before = nullDevice.stats().bytesInUse;
    const auto cube = device.createRenderTexture(desc);
    CHECK(cube->isCube());
    CHECK(cube->mipLevels() == 2);
    CHECK(nullDevice.stats().bytesInUse - before == (8u * 8u + 4u * 4u) * 6u * 8u); // six faces, two levels, 8 bytes a pixel

    const auto layout = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
    const Rhi::BindGroupEntry entry{0, nullptr, cube.get()};
    const auto group = device.createBindGroup(*layout, {&entry, 1});
    const auto face = pipelineFor(device, Rhi::Format::Rgba16Float, Rhi::Format::Undefined, 1);
    const auto screen = pipelineFor(device, Rhi::Format::Rgba8Srgb, Rhi::Format::Depth32Float, 1);

    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    for (uint32_t mip = 0; mip < 2; ++mip) {
        for (uint32_t side = 0; side < 6; ++side) {
            commands->beginRendering(*cube, side, mip, {});
            CHECK_NOTHROW(commands->setPipeline(*face));
            commands->endRendering();
            commands->beginRendering({});
            commands->setPipeline(*screen);
            if (mip == 1 && side == 5) {
                CHECK_NOTHROW(commands->setBindGroup(0, *group)); // the last part was just drawn: now the whole cube is readable
            } else {
                CHECK_THROWS_WITH_AS(commands->setBindGroup(0, *group), doctest::Contains("before anything was drawn"), std::logic_error);
            }
            commands->endRendering();
        }
    }
    target->endFrame();
    CHECK(nullDevice.stats().renderTexturePasses == 12);
}

TEST_CASE("a cube texture is drawn into by face and mip level only, and the numbers must exist")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::RenderTextureDesc desc;
    desc.extent = {8, 8};
    desc.cube = true;
    desc.mipLevels = 3;
    const auto cube = device.createRenderTexture(desc);
    desc.cube = false;
    desc.mipLevels = 1;
    const auto flat = device.createRenderTexture(desc);

    Rhi::CommandList* commands = target->beginFrame();
    CHECK_THROWS_AS(commands->beginRendering(*cube, {}), std::invalid_argument);          // which face?
    CHECK_THROWS_AS(commands->beginRendering(*cube, 6, 0, {}), std::invalid_argument);    // there are six
    CHECK_THROWS_AS(commands->beginRendering(*cube, 0, 3, {}), std::invalid_argument);    // three levels: 0, 1, 2
    CHECK_THROWS_AS(commands->beginRendering(*flat, 1, 0, {}), std::invalid_argument);    // a flat texture has no faces
    CHECK_NOTHROW(commands->beginRendering(*flat, 0, 0, {}));                             // but face 0 level 0 is the texture itself
    commands->endRendering();
    target->endFrame();
}

TEST_CASE("a cube texture needs a colour format, square faces, one sample, no depth and levels that exist, and only cubes have levels")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    const auto make = [&](auto change) {
        Rhi::RenderTextureDesc desc;
        desc.extent = {16, 16};
        desc.cube = true;
        change(desc);
        return device.createRenderTexture(desc);
    };
    CHECK_NOTHROW(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.mipLevels = 5; })));
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.extent = {16, 8}; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.colorFormat = Rhi::Format::Undefined; d.depthFormat = Rhi::Format::Depth32Float; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.depthFormat = Rhi::Format::Depth32Float; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.samples = 2; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.mipLevels = 6; })), std::invalid_argument); // 16 has five levels: 16, 8, 4, 2, 1
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.mipLevels = 0; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.cube = false; d.mipLevels = 2; })), std::invalid_argument);
}


TEST_CASE("the null backend checks instance layouts, and a draw with per-instance data needs a buffer for it")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    Rhi::PipelineDesc desc;
    desc.shader = "overlay";

    SUBCASE("a good layout") {
        desc.instanceLayout = {16, {{4, Rhi::VertexFormat::Float4, 0}}};
        CHECK_NOTHROW(static_cast<void>(device.createPipeline(desc)));
    }
    SUBCASE("an attribute that reaches past the instance") {
        desc.instanceLayout = {16, {{4, Rhi::VertexFormat::Float4, 4}}};
        CHECK_THROWS_AS(static_cast<void>(device.createPipeline(desc)), std::invalid_argument);
    }
    SUBCASE("two attributes for the same input") {
        desc.instanceLayout = {32, {{4, Rhi::VertexFormat::Float4, 0}, {4, Rhi::VertexFormat::Float4, 16}}};
        CHECK_THROWS_AS(static_cast<void>(device.createPipeline(desc)), std::invalid_argument);
    }
    SUBCASE("an input that the vertex layout has too") {
        desc.vertexLayout = {16, {{0, Rhi::VertexFormat::Float4, 0}}};
        desc.instanceLayout = {16, {{0, Rhi::VertexFormat::Float4, 0}}};
        CHECK_THROWS_AS(static_cast<void>(device.createPipeline(desc)), std::invalid_argument);
    }
    SUBCASE("a stride without attributes, and attributes without a stride") {
        desc.instanceLayout = {16, {}};
        CHECK_THROWS_AS(static_cast<void>(device.createPipeline(desc)), std::invalid_argument);
        desc.instanceLayout = {0, {{4, Rhi::VertexFormat::Float4, 0}}};
        CHECK_THROWS_AS(static_cast<void>(device.createPipeline(desc)), std::invalid_argument);
    }
    SUBCASE("drawing without the buffer of the instances") {
        desc.instanceLayout = {16, {{4, Rhi::VertexFormat::Float4, 0}}};
        const auto pipeline = device.createPipeline(desc);
        const auto vertices = device.createBuffer({64, Rhi::BufferUsage::Vertex, Rhi::MemoryKind::CpuWritable}, nullptr);
        const auto indices = device.createBuffer({12, Rhi::BufferUsage::Index, Rhi::MemoryKind::CpuWritable}, nullptr);
        const auto instances = device.createBuffer({64, Rhi::BufferUsage::Vertex, Rhi::MemoryKind::CpuWritable}, nullptr);
        auto target = device.createOffscreenTarget({16, 16});
        Rhi::CommandList* commands = target->beginFrame();
        REQUIRE(commands != nullptr);
        commands->beginRendering({{0, 0, 0, 1}, 1.0f});
        commands->setPipeline(*pipeline);
        commands->setVertexBuffer(*vertices);
        commands->setIndexBuffer(*indices);
        CHECK_THROWS_AS(commands->drawIndexed(3), std::logic_error);
        commands->setInstanceBuffer(*instances);
        CHECK_NOTHROW(commands->drawIndexedInstanced(3, 4, 0));
        CHECK(nullDevice.stats().instances == 4);
        CHECK(nullDevice.stats().indices == 12);
    }
}

TEST_CASE("the null backend checks the viewport of a pass: it needs a pass, some size and, for a render texture, a place inside it")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    CHECK_THROWS_AS(commands->setViewport(0, 0, 8, 8), std::logic_error); // no pass is open

    Rhi::RenderTextureDesc desc;
    desc.extent = {64, 64};
    desc.colorFormat = Rhi::Format::Undefined;
    desc.depthFormat = Rhi::Format::Depth32Float;
    const auto atlas = device.createRenderTexture(desc);
    commands->beginRendering(*atlas, {{0, 0, 0, 1}, 1.0f});
    CHECK_NOTHROW(commands->setViewport(0, 0, 32, 32));
    CHECK_NOTHROW(commands->setViewport(32, 32, 32, 32)); // the last quarter
    CHECK_THROWS_AS(commands->setViewport(0, 0, 0, 8), std::invalid_argument);
    CHECK_THROWS_AS(commands->setViewport(33, 0, 32, 32), std::invalid_argument); // reaches past the right edge
    CHECK_THROWS_AS(commands->setViewport(0, 40, 8, 32), std::invalid_argument);  // and the bottom
    CHECK(nullDevice.stats().viewports == 2);
    commands->endRendering();
    target->endFrame();
}

TEST_CASE("the null backend counts instanced draws without an index buffer, and checks that the instance buffer is there when the pipeline needs one")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    Rhi::PipelineDesc desc;
    desc.shader = "overlay";
    desc.vertexLayout.none = true;
    desc.instanceLayout = {16, {{1, Rhi::VertexFormat::Float4, 0}}};
    desc.blend = Rhi::BlendMode::Additive;
    const auto pipeline = device.createPipeline(desc);
    CHECK(nullDevice.stats().blendedPipelines == 1);
    CHECK(nullDevice.stats().additivePipelines == 1);

    const auto instances = device.createBuffer({160, Rhi::BufferUsage::Vertex, Rhi::MemoryKind::CpuWritable}, nullptr);
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    CHECK_THROWS_AS(commands->drawInstanced(6, 10, 0), std::logic_error); // no pass
    commands->beginRendering({{0, 0, 0, 1}, 1.0f});
    CHECK_THROWS_AS(commands->drawInstanced(6, 10, 0), std::logic_error); // no pipeline
    commands->setPipeline(*pipeline);
    CHECK_THROWS_AS(commands->drawInstanced(6, 10, 0), std::logic_error); // the pipeline reads instances, and there is no buffer
    commands->setInstanceBuffer(*instances);
    CHECK_NOTHROW(commands->drawInstanced(6, 10, 0));
    commands->endRendering();
    target->endFrame();
    CHECK(nullDevice.stats().draws == 1);
    CHECK(nullDevice.stats().unindexedDraws == 1);
    CHECK(nullDevice.stats().vertices == 60);
    CHECK(nullDevice.stats().instances == 10);
}

TEST_CASE("a render texture with extra colour images is written by one pass, its pipeline must have the same outputs, and each image is read by its attachment number")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::RenderTextureDesc desc;
    desc.extent = {16, 16};
    desc.extraColorFormats = {Rhi::Format::Rg16Float};
    const size_t bytes = nullDevice.stats().bytesInUse;
    const auto texture = device.createRenderTexture(desc);
    CHECK(texture->extraColorCount() == 1);
    CHECK(nullDevice.stats().bytesInUse - bytes == 16u * 16u * (8u + 4u)); // the colour image and the velocity

    const auto layout = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, {1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
    const Rhi::BindGroupEntry entries[] = {{0, nullptr, texture.get(), 0}, {1, nullptr, texture.get(), 1}};
    CHECK_NOTHROW(static_cast<void>(device.createBindGroup(*layout, entries)));
    const Rhi::BindGroupEntry beyond[] = {{0, nullptr, texture.get(), 2}, {1, nullptr, texture.get(), 0}};
    CHECK_THROWS_AS(static_cast<void>(device.createBindGroup(*layout, beyond)), std::invalid_argument);

    Rhi::PipelineDesc withExtra;
    withExtra.shader = "mesh";
    withExtra.colorFormat = Rhi::Format::Rgba16Float;
    withExtra.extraColorFormats = {Rhi::Format::Rg16Float};
    const auto matching = device.createPipeline(withExtra);
    withExtra.extraColorFormats = {Rhi::Format::Rgba16Float};
    const auto wrongFormat = device.createPipeline(withExtra);
    withExtra.extraColorFormats = {};
    const auto without = device.createPipeline(withExtra);
    const auto screenPipeline = pipelineFor(device, Rhi::Format::Rgba8Srgb, Rhi::Format::Depth32Float, 1);

    Rhi::CommandList* commands = target->beginFrame();
    commands->beginRendering(*texture, {});
    CHECK_NOTHROW(commands->setPipeline(*matching));
    CHECK_THROWS_WITH_AS(commands->setPipeline(*wrongFormat), doctest::Contains("extra outputs"), std::logic_error);
    CHECK_THROWS_WITH_AS(commands->setPipeline(*without), doctest::Contains("extra outputs"), std::logic_error);
    commands->endRendering();
    CHECK_NOTHROW(static_cast<void>(device.createBindGroup(*layout, entries)));
    commands->beginRendering({});
    commands->setPipeline(*screenPipeline);
    CHECK_NOTHROW(commands->setBindGroup(0, *device.createBindGroup(*layout, entries))); // both images were drawn by the one pass
    commands->endRendering();
    target->endFrame();
}

TEST_CASE("extra colour images need a colour image, one sample and no cube, and at most three of the formats a render target has")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    const auto make = [&](auto change) {
        Rhi::RenderTextureDesc desc;
        desc.extent = {16, 16};
        change(desc);
        return device.createRenderTexture(desc);
    };
    CHECK_NOTHROW(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.extraColorFormats = {Rhi::Format::Rg16Float, Rhi::Format::Rgba16Float, Rhi::Format::Rgba8Unorm}; })));
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.extraColorFormats = {Rhi::Format::Rg16Float, Rhi::Format::Rg16Float, Rhi::Format::Rg16Float, Rhi::Format::Rg16Float}; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.extraColorFormats = {Rhi::Format::Depth32Float}; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.extraColorFormats = {Rhi::Format::Rg16Float}; d.samples = 4; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.extraColorFormats = {Rhi::Format::Rg16Float}; d.cube = true; })), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(make([](Rhi::RenderTextureDesc& d) { d.extraColorFormats = {Rhi::Format::Rg16Float}; d.colorFormat = Rhi::Format::Undefined; d.depthFormat = Rhi::Format::Depth32Float; })), std::invalid_argument);
}

TEST_CASE("a render texture can be drawn over once it has been drawn into, but a frame's own image and anything else cannot")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::RenderTextureDesc desc;
    desc.extent = {16, 16};
    const auto texture = device.createRenderTexture(desc);
    Rhi::RenderingDesc over;
    over.keepColor = true;

    Rhi::CommandList* commands = target->beginFrame();
    CHECK_THROWS_WITH_AS(commands->beginRendering(*texture, over), doctest::Contains("drawn into already"), std::logic_error); // nothing to keep yet
    commands->beginRendering(*texture, {});
    commands->endRendering();
    CHECK_NOTHROW(commands->beginRendering(*texture, over));
    commands->endRendering();
    CHECK_THROWS_AS(commands->beginRendering(over), std::invalid_argument); // the frame's own image
    desc.depthFormat = Rhi::Format::Depth32Float;
    desc.samples = 4;
    const auto anti = device.createRenderTexture(desc);
    commands->beginRendering(*anti, {});
    commands->endRendering();
    CHECK_THROWS_AS(commands->beginRendering(*anti, over), std::invalid_argument); // the samples are not kept
    target->endFrame();
}


TEST_CASE("a CpuReadable buffer is read back, and the other kinds of buffer refuse it")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    const auto readable = device.createBuffer({16, Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuReadable}, nullptr);
    uint8_t bytes[16];
    CHECK_NOTHROW(readable->read(bytes, 16));
    CHECK_NOTHROW(readable->read(bytes, 4, 12));
    CHECK_THROWS_AS(readable->read(bytes, 4, 14), std::out_of_range);
    CHECK_THROWS_AS(readable->write(bytes, 16), std::logic_error); // the GPU writes it, not the CPU
    const auto writable = device.createBuffer({16, Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuWritable}, nullptr);
    CHECK_THROWS_AS(writable->read(bytes, 16), std::logic_error);
}

TEST_CASE("copyToBuffer fills a CpuReadable buffer outside a pass, and refuses what cannot be copied")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::RenderTextureDesc desc;
    desc.extent = {4, 2};
    desc.colorFormat = Rhi::Format::Rgba8Unorm;
    const auto image = device.createRenderTexture(desc);
    const auto big = device.createBuffer({4 * 2 * 4, Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuReadable}, nullptr);
    const auto small = device.createBuffer({4 * 2 * 4 - 1, Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuReadable}, nullptr);
    const auto notReadable = device.createBuffer({64, Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuWritable}, nullptr);
    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering(*image, {});
    commands->endRendering();

    CHECK_NOTHROW(commands->copyToBuffer(*image, *big));
    CHECK(nullDevice.stats().copiesToBuffer == 1);
    CHECK_THROWS_AS(commands->copyToBuffer(*image, *small), std::invalid_argument);
    CHECK_THROWS_AS(commands->copyToBuffer(*image, *notReadable), std::invalid_argument);
    commands->beginRendering({});
    CHECK_THROWS_AS(commands->copyToBuffer(*image, *big), std::logic_error); // a pass is open
    commands->endRendering();
    target->endFrame();
}

TEST_CASE("copyToBuffer refuses a cube, an anti-aliased texture and a depth texture")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    const auto buffer = device.createBuffer({4096, Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuReadable}, nullptr);
    Rhi::RenderTextureDesc cube;
    cube.extent = {4, 4};
    cube.cube = true;
    Rhi::RenderTextureDesc multisampled;
    multisampled.extent = {4, 4};
    multisampled.samples = 4;
    multisampled.depthFormat = Rhi::Format::Depth32Float;
    Rhi::RenderTextureDesc depth;
    depth.extent = {4, 4};
    depth.colorFormat = Rhi::Format::Undefined;
    depth.depthFormat = Rhi::Format::Depth32Float;
    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    for (const Rhi::RenderTextureDesc& desc : {cube, multisampled, depth}) {
        const auto texture = device.createRenderTexture(desc);
        CHECK_THROWS_AS(commands->copyToBuffer(*texture, *buffer), std::invalid_argument);
    }
    target->endFrame();
}

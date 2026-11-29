// Tests of VulkanCommandList: the recording of draws into a Vulkan command buffer, tried through a target on a real GPU.
#include <doctest/doctest.h>

#include <cstring>
#include <vector>
#include "rhi/vulkan/backend/VulkanCommandList.hpp"
#include "fixtures/VulkanDeviceFixture.hpp"

using namespace Lens;
using namespace Lens::Rhi;
using namespace LensTest;

namespace {

    // A one-triangle mesh pipeline set up the way the renderer sets it up, to see what really reaches the picture.
    struct Triangle {
        std::unique_ptr<BindGroupLayout> frameLayout;
        std::unique_ptr<BindGroupLayout> materialLayout;
        std::unique_ptr<Pipeline> pipeline;
        std::unique_ptr<Buffer> frameBuffer;
        std::unique_ptr<BindGroup> frameGroup;
        std::unique_ptr<BindGroup> materialGroup;
        std::unique_ptr<Buffer> materialBuffer;
        std::vector<std::unique_ptr<Texture>> textures;
    };

} // namespace

TEST_CASE("regions and an empty pass can be recorded, with or without a GPU timer behind them")
{
    REQUIRE_VULKAN_DEVICE(device);
    const auto target = device->createOffscreenTarget({16, 16});
    CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRegion("Frame");
    commands->beginRendering({{0.1f, 0.2f, 0.3f, 1.0f}, 1.0f});
    commands->beginRegion("Inside");
    commands->endRegion();
    commands->endRendering();
    commands->endRegion();
    target->endFrame();
    CHECK(target->readback().width == 16);
}

TEST_CASE("an anti-aliased pass into a render texture is recorded with the resolve step")
{
    REQUIRE_VULKAN_DEVICE(device);
    if ((device->sampleCounts() & 2u) == 0) {
        MESSAGE("This GPU has no 2 samples: skipped");
        return;
    }
    const auto target = device->createOffscreenTarget({16, 16});
    RenderTextureDesc desc;
    desc.extent = {16, 16};
    desc.samples = 2;
    desc.depthFormat = Format::Depth32Float;
    const auto texture = device->createRenderTexture(desc);
    CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering(*texture, {{1.0f, 1.0f, 1.0f, 1.0f}, 1.0f});
    commands->endRendering();
    commands->beginRendering({{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
    commands->endRendering();
    target->endFrame();
    CHECK_NOTHROW(static_cast<void>(target->readback())); // waits for the GPU: the resolve and the layout changes were valid
}

TEST_CASE("the real mesh pipeline draws a triangle, with an instance buffer and both buffers")
{
    REQUIRE_VULKAN_DEVICE(device);
    // The picture of a big triangle that covers all of the clip space, drawn with the whole target or with a viewport on its top left quarter.
    const auto draw = [&](bool quarter) {
        const auto target = device->createOffscreenTarget({32, 32});

        // Set 0 (the frame) and set 1 (the material), as the engine lays them out.
        const auto frameLayout = device->createBindGroupLayout({{{0, BindingType::UniformBuffer, ShaderStage::Vertex | ShaderStage::Fragment},
                                                                  {1, BindingType::SampledTexture, ShaderStage::Fragment},
                                                                  {2, BindingType::SampledTexture, ShaderStage::Fragment},
                                                                  {3, BindingType::SampledTexture, ShaderStage::Fragment},
                                                              {4, BindingType::SampledTexture, ShaderStage::Fragment},
                                                              {5, BindingType::SampledTexture, ShaderStage::Fragment},
                                                              {6, BindingType::SampledTexture, ShaderStage::Fragment}}}); // the uniforms, the shadow map, the two cubes, the occlusion, the probes and the global illumination
        std::vector<BindingDesc> materialBindings{{0, BindingType::UniformBuffer, ShaderStage::Fragment}};
        for (uint32_t binding = 1; binding <= 5; ++binding) materialBindings.push_back({binding, BindingType::SampledTexture, ShaderStage::Fragment});
        const auto materialLayout = device->createBindGroupLayout({materialBindings});

        PipelineDesc desc;
        desc.shader = "mesh";
        desc.colorFormat = target->colorFormat();
        desc.depthFormat = target->depthFormat();
        desc.bindGroupLayouts = {frameLayout.get(), materialLayout.get()};
        desc.instanceLayout.stride = 80; // the model matrix, as four columns at the inputs 4 to 7, and the fade at 8
        for (uint32_t column = 0; column < 5; ++column) desc.instanceLayout.attributes.push_back({4 + column, VertexFormat::Float4, column * 16});
        desc.cull = CullMode::None; // whichever way the triangle is wound, it is drawn
        const auto pipeline = device->createPipeline(desc);

        // A frame whose camera is the identity: the triangle below is already in clip space.
        std::vector<float> frame(2368, 0.0f); // 9472 bytes: the block of the shader (it ends with the masks of the lights of the tiles: all zero, so no light reaches any tile)
        for (const size_t diagonal : {size_t{0}, size_t{5}, size_t{10}, size_t{15}, size_t{16}, size_t{21}, size_t{26}, size_t{31}}) frame[diagonal] = 1.0f; // view and projection
        frame[34] = -1.0f;                                                                    // the sun's direction must not be zero (it is normalised)
        frame[40] = 1.0f; frame[41] = 1.0f; frame[42] = 1.0f;                                // ambient light: white, so no sun is needed
        const uint32_t pictureSize[2] = {32, 32}; // counts.y and counts.z: the shader finds its tile of lights from the size of the picture
        std::memcpy(&frame[45], pictureSize, sizeof(pictureSize));
        const auto frameBuffer = device->createBuffer({frame.size() * sizeof(float), BufferUsage::Uniform, MemoryKind::CpuWritable}, frame.data());
        // The shadow map: a depth texture that the frame draws into first (nothing: it stays cleared, so nothing is in shadow).
        RenderTextureDesc shadowDesc;
        shadowDesc.extent = {4, 4};
        shadowDesc.colorFormat = Format::Undefined;
        shadowDesc.depthFormat = Format::Depth32Float;
        const auto shadowMap = device->createRenderTexture(shadowDesc);
        // The two cubes of the environment: empty ones (cleared by the frame), as the engine binds when a scene has no environment.
        RenderTextureDesc cubeDesc;
        cubeDesc.cube = true;
        cubeDesc.colorFormat = Format::Rgba16Float;
        cubeDesc.extent = {2, 2};
        const auto emptyCube = device->createRenderTexture(cubeDesc);
    // The ambient occlusion: one white pixel (cleared by the frame), as the engine binds when there is none.
    RenderTextureDesc occlusionDesc;
    occlusionDesc.colorFormat = Format::Rgba8Unorm;
    occlusionDesc.extent = {1, 1};
    const auto occlusion = device->createRenderTexture(occlusionDesc);
    const uint8_t noProbe[4] = {0, 0, 0, 0}; // no light probes: one empty pixel
    const auto probes = device->createTexture({1, 1, Format::Rgba8Unorm, 1, {}}, noProbe);
        const BindGroupEntry frameEntries[] = {{0, frameBuffer.get(), nullptr}, {1, nullptr, shadowMap.get()}, {2, nullptr, emptyCube.get()}, {3, nullptr, emptyCube.get()}, {4, nullptr, occlusion.get()}, {5, nullptr, probes.get()}};
        const auto frameGroup = device->createBindGroup(*frameLayout, frameEntries);

        std::vector<float> material{1, 1, 1, 1, 0, 0, 0, 1, 0, 1, 1, 0.5f, 0, 0, 0, 0}; // white, rough, opaque
        const auto materialBuffer = device->createBuffer({64, BufferUsage::Uniform, MemoryKind::CpuWritable}, material.data());
        const std::vector<uint8_t> white{255, 255, 255, 255};
        std::vector<std::unique_ptr<Texture>> textures;
        std::vector<BindGroupEntry> entries{{0, materialBuffer.get(), nullptr}};
        for (uint32_t binding = 1; binding <= 5; ++binding) {
            textures.push_back(device->createTexture({1, 1, Format::Rgba8Unorm, 1, {}}, white.data()));
            entries.push_back({binding, nullptr, textures.back().get()});
        }
        const auto materialGroup = device->createBindGroup(*materialLayout, entries);

        // One big triangle covering the picture (position, normal, uv, tangent).
        const float vertices[] = {-1, -1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 3, -1, 0, 0, 0, 1, 2, 0, 0, 0, 0, 0, -1, 3, 0, 0, 0, 1, 0, 2, 0, 0, 0, 0};
        const uint32_t indices[] = {0, 1, 2};
        const auto vertexBuffer = device->createBuffer({sizeof(vertices), BufferUsage::Vertex, MemoryKind::GpuOnly}, vertices);
        const auto indexBuffer = device->createBuffer({sizeof(indices), BufferUsage::Index, MemoryKind::GpuOnly}, indices);

        CommandList* commands = target->beginFrame();
        REQUIRE(commands != nullptr);
        for (uint32_t face = 0; face < 6; ++face) {
            commands->beginRendering(*emptyCube, face, 0, {});
            commands->endRendering();
        }
        commands->beginRendering(*shadowMap, {{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
        commands->endRendering();
        commands->beginRendering(*occlusion, {{1.0f, 1.0f, 1.0f, 1.0f}, 1.0f});
        commands->endRendering();
        commands->beginRendering({{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
        if (quarter) commands->setViewport(0, 0, 16, 16); // only the top left quarter of the picture
        commands->setPipeline(*pipeline);
        commands->setBindGroup(0, *frameGroup);
        commands->setBindGroup(1, *materialGroup);
        const float identity[20] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, /* the fade: every pixel */ 1, 0, 0, 0};
        const auto instanceBuffer = device->createBuffer({sizeof(identity), BufferUsage::Vertex, MemoryKind::CpuWritable}, identity);
        commands->setVertexBuffer(*vertexBuffer);
        commands->setInstanceBuffer(*instanceBuffer);
        commands->setIndexBuffer(*indexBuffer);
        commands->drawIndexed(3);
        commands->endRendering();
        target->endFrame();

        return target->readback();
    };

    const ImageData image = draw(false);
    const size_t middle = (16 * 32 + 16) * 4;
    CHECK(image.pixels[middle] > 100); // the triangle is lit, not the black it was cleared to
    CHECK(image.pixels[middle + 3] == 255);

    // With a viewport on the top left quarter the triangle is drawn there and nowhere else.
    const ImageData quarter = draw(true);
    const auto at = [&](size_t x, size_t y) { return quarter.pixels[(y * 32 + x) * 4]; };
    CHECK(at(8, 8) > 100);   // inside the quarter
    CHECK(at(24, 8) == 0);   // outside it: still the clear colour
    CHECK(at(8, 24) == 0);
    CHECK(at(24, 24) == 0);
}

TEST_CASE("copyToBuffer on a real GPU brings a drawn colour to a CpuReadable buffer, and refuses what the null backend refuses")
{
    REQUIRE_VULKAN_DEVICE(device);
    const auto target = device->createOffscreenTarget({16, 16});
    RenderTextureDesc desc;
    desc.extent = {4, 2};
    desc.colorFormat = Format::Rgba8Unorm;
    const auto image = device->createRenderTexture(desc);
    const auto readable = device->createBuffer({4 * 2 * 4, BufferUsage::Uniform, MemoryKind::CpuReadable}, nullptr);
    const auto small = device->createBuffer({4 * 2 * 4 - 1, BufferUsage::Uniform, MemoryKind::CpuReadable}, nullptr);
    const auto writable = device->createBuffer({64, BufferUsage::Uniform, MemoryKind::CpuWritable}, nullptr);

    CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering(*image, {{1.0f, 0.0f, 0.0f, 1.0f}, 1.0f}); // red
    commands->endRendering();
    CHECK_THROWS_AS(commands->copyToBuffer(*image, *small), std::invalid_argument);
    CHECK_THROWS_AS(commands->copyToBuffer(*image, *writable), std::invalid_argument);
    commands->copyToBuffer(*image, *readable);
    commands->copyToBuffer(*image, *readable); // the texture is readable again after a copy, so a second one is fine
    commands->beginRendering({});
    CHECK_THROWS_AS(commands->copyToBuffer(*image, *readable), std::logic_error); // a pass is open on the target (a render texture pass would be refused too)
    commands->endRendering();
    target->endFrame();
    device->waitIdle();

    std::vector<uint8_t> pixels(4 * 2 * 4);
    readable->read(pixels.data(), pixels.size());
    for (size_t pixel = 0; pixel < 8; ++pixel) {
        CHECK(pixels[pixel * 4 + 0] == 255);
        CHECK(pixels[pixel * 4 + 1] == 0);
        CHECK(pixels[pixel * 4 + 2] == 0);
    }
    CHECK_THROWS_AS(writable->read(pixels.data(), 4), std::logic_error);
}

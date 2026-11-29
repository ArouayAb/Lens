// Tests of ToneMapPass: reading the HDR image into the picture. On the null backend the use of the interface is checked; on a real GPU the pixels
// are compared with the curves of ToneMapping.cpp, which is what keeps the shader and the C++ reference from drifting apart.
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include "engine/post/ToneMapPass.hpp"
#include "rhi/null/NullDevice.hpp"
#include "fixtures/VulkanDeviceFixture.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

TEST_CASE("the pass cannot draw before it has a source, and then draws one triangle with the exposure and the curve")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::RenderTextureDesc desc;
    desc.extent = {16, 16};
    const auto scene = device.createRenderTexture(desc);
    ToneMapPass pass(device, *target);

    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering(*scene, {});
    commands->endRendering();
    commands->beginRendering({});
    CHECK_THROWS_AS(pass.draw(*commands, 0.0f, ToneMapper::Aces), std::logic_error);
    pass.setSource(*scene);
    CHECK_NOTHROW(pass.draw(*commands, 1.0f, ToneMapper::Neutral));
    commands->endRendering();
    target->endFrame();

    CHECK(nullDevice.stats().draws == 1);
    CHECK(nullDevice.stats().unindexedDraws == 1);
    CHECK(nullDevice.stats().vertices == 3);
    CHECK(nullDevice.stats().pushConstantBytes == 48); // the exposure factor, the curve, how much glow, whether there are reflections, and the grade and the vignette
    CHECK(nullDevice.stats().pipelines == 1);
}

TEST_CASE("the scene bindings are the group of the scene image alone, and need the inputs they name")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    Rhi::RenderTextureDesc desc;
    desc.extent = {16, 16};
    const auto scene = device.createRenderTexture(desc);
    ToneMapPass pass(device, *target);
    CHECK_THROWS_AS((void)pass.sceneBindings(false), std::logic_error); // no source yet
    pass.setSource(*scene);
    const Rhi::BindGroup& first = pass.sceneBindings(false);
    CHECK(&pass.sceneBindings(false) == &first);                        // made once, handed out again
    CHECK_THROWS_AS((void)pass.sceneBindings(true), std::logic_error);  // the blurred image was not set
    const auto blurred = device.createRenderTexture(desc);
    pass.setBlurred(*blurred);
    CHECK_NOTHROW((void)pass.sceneBindings(true));
}

TEST_CASE("a new source can be set when the scene image is made again")
{
    Rhi::Null::NullDevice nullDevice;
    Rhi::Device& device = nullDevice;
    auto target = device.createOffscreenTarget({16, 16});
    ToneMapPass pass(device, *target);
    Rhi::RenderTextureDesc desc;
    desc.extent = {16, 16};
    const auto first = device.createRenderTexture(desc);
    desc.extent = {32, 32};
    const auto second = device.createRenderTexture(desc);

    pass.setSource(*first);
    pass.setSource(*second); // the old bind group is replaced
    Rhi::CommandList* commands = target->beginFrame();
    commands->beginRendering(*second, {});
    commands->endRendering();
    commands->beginRendering({});
    CHECK_NOTHROW(pass.draw(*commands, 0.0f, ToneMapper::Linear));
    commands->endRendering();
    target->endFrame();
}

TEST_CASE("on a real GPU the shader gives what the C++ curves give, for every curve and several exposures")
{
    REQUIRE_VULKAN_DEVICE(device);
    auto target = device->createOffscreenTarget({8, 8});
    Rhi::RenderTextureDesc desc;
    desc.extent = {8, 8};
    const auto scene = device->createRenderTexture(desc);
    ToneMapPass pass(*device, *target);
    pass.setSource(*scene);

    struct Light {
        float r, g, b;
    };
    // Values that a 16-bit float holds exactly or almost: dark, middle grey, a colour, and light far above 1.
    const Light lights[] = {{0.0f, 0.0f, 0.0f}, {0.18f, 0.18f, 0.18f}, {2.0f, 0.5f, 0.125f}, {0.03125f, 1.0f, 40.0f}, {16.0f, 16.0f, 16.0f}};
    for (const ToneMapper mapper : {ToneMapper::Aces, ToneMapper::Reinhard, ToneMapper::Neutral, ToneMapper::Linear}) {
        for (const float stops : {-1.0f, 0.0f, 1.5f}) {
            for (const Light& light : lights) {
                Rhi::CommandList* commands = target->beginFrame();
                REQUIRE(commands != nullptr);
                commands->beginRendering(*scene, {{light.r, light.g, light.b, 1.0f}, 1.0f});
                commands->endRendering();
                commands->beginRendering({{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
                pass.draw(*commands, stops, mapper);
                commands->endRendering();
                target->endFrame();

                const ImageData image = target->readback();
                const size_t offset = (static_cast<size_t>(image.height / 2) * image.width + image.width / 2) * 4;

                const float factor = exposureFactor(stops);
                const Vec3 expected = toneMap({light.r * factor, light.g * factor, light.b * factor}, mapper);
                const float wanted[3] = {expected.x, expected.y, expected.z};
                for (size_t channel = 0; channel < 3; ++channel) {
                    const double wantedByte = std::round(linearToSrgb(wanted[channel]) * 255.0f);
                    INFO("curve " << static_cast<int>(mapper) << ", " << stops << " stops, light " << light.r << " " << light.g << " " << light.b
                                  << ", channel " << channel);
                    CHECK(std::abs(static_cast<double>(image.pixels[offset + channel]) - wantedByte) <= 2.0);
                }
                CHECK(image.pixels[offset + 3] == 255);
            }
        }
    }
}

TEST_CASE("on a real GPU an anti-aliased scene image is averaged before it is tone mapped")
{
    REQUIRE_VULKAN_DEVICE(device);
    if ((device->sampleCounts() & 4u) == 0) {
        MESSAGE("This GPU has no 4 samples: skipped");
        return;
    }
    auto target = device->createOffscreenTarget({8, 8});
    Rhi::RenderTextureDesc desc;
    desc.extent = {8, 8};
    desc.samples = 4;
    desc.depthFormat = Rhi::Format::Depth32Float;
    const auto scene = device->createRenderTexture(desc);
    ToneMapPass pass(*device, *target);
    pass.setSource(*scene);

    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering(*scene, {{3.0f, 3.0f, 3.0f, 1.0f}, 1.0f});
    commands->endRendering();
    commands->beginRendering({{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
    pass.draw(*commands, 0.0f, ToneMapper::Reinhard);
    commands->endRendering();
    target->endFrame();
    const ImageData image = target->readback();
    const size_t offset = (4 * image.width + 4) * 4;
    const double wantedByte = std::round(linearToSrgb(0.75f) * 255.0f); // Reinhard(3) = 3/4
    CHECK(std::abs(static_cast<double>(image.pixels[offset]) - wantedByte) <= 2.0);
}

TEST_CASE("on a real GPU the grade and the vignette give what the C++ gives, in the middle and at a corner")
{
    REQUIRE_VULKAN_DEVICE(device);
    auto target = device->createOffscreenTarget({16, 16});
    Rhi::RenderTextureDesc desc;
    desc.extent = {16, 16};
    const auto scene = device->createRenderTexture(desc);
    ToneMapPass pass(*device, *target);
    pass.setSource(*scene);

    ColorGrade grades[3];
    grades[0].saturation = 0.3f;
    grades[1].contrast = 1.6f;
    grades[1].warmth = 0.5f;
    grades[2].vignette = 0.8f;
    grades[2].vignetteRadius = 0.2f;
    grades[2].contrast = 0.7f;
    for (const ColorGrade& grade : grades) {
        const float light[3] = {0.6f, 0.25f, 0.1f};
        Rhi::CommandList* commands = target->beginFrame();
        REQUIRE(commands != nullptr);
        commands->beginRendering(*scene, {{light[0], light[1], light[2], 1.0f}, 1.0f});
        commands->endRendering();
        commands->beginRendering({{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
        pass.draw(*commands, 0.0f, ToneMapper::Linear, 0.0f, false, false, grade);
        commands->endRendering();
        target->endFrame();
        const ImageData image = target->readback();
        for (const auto& place : {std::pair{8u, 8u}, std::pair{0u, 0u}, std::pair{15u, 3u}}) {
            const float u = (static_cast<float>(place.first) + 0.5f) / 16.0f;
            const float v = (static_cast<float>(place.second) + 0.5f) / 16.0f;
            const Vec3 graded = colorGrade(toneMap({light[0], light[1], light[2]}, ToneMapper::Linear), grade);
            const float factor = vignetteFactor(u, v, grade);
            const float wanted[3] = {graded.x * factor, graded.y * factor, graded.z * factor};
            const size_t offset = (static_cast<size_t>(place.second) * image.width + place.first) * 4;
            for (size_t channel = 0; channel < 3; ++channel) {
                INFO("place " << place.first << "," << place.second << ", channel " << channel);
                CHECK(std::abs(static_cast<double>(image.pixels[offset + channel]) - std::round(linearToSrgb(wanted[channel]) * 255.0f)) <= 3.0);
            }
        }
    }
}

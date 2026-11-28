// Tests of EnvironmentBuilder: the passes that draw the cubes of an environment.
#include <doctest/doctest.h>

#include "engine/environment/EnvironmentBuilder.hpp"
#include "rhi/null/NullDevice.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    // The six faces of the sky and the six faces of each of the levels of the blurred cube.
    constexpr uint64_t passesOfOneEnvironment = 6 + 6 * environmentSpecularLevels;

    HdrImage grey()
    {
        HdrImage image;
        image.width = 2;
        image.height = 1;
        image.rgb = {1, 1, 1, 1, 1, 1};
        return image;
    }

} // namespace

TEST_CASE("a sky of colours is drawn into its six faces, and then blurred into every face of every level")
{
    Rhi::Null::NullDevice device;
    auto target = device.createOffscreenTarget({8, 8});
    EnvironmentBuilder builder(device);
    Environment environment(device, SkyDesc{}, "sky");

    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    const uint64_t before = device.stats().renderTexturePasses;
    builder.build(environment, *commands);
    CHECK(device.stats().renderTexturePasses == before + passesOfOneEnvironment);
    CHECK(environment.built());
    CHECK(environment.skyGroup() != nullptr);
    CHECK(environment.equirectGroup() == nullptr);
    target->endFrame();
}

TEST_CASE("a picture of the sky is drawn into the six faces first, then blurred the same way")
{
    Rhi::Null::NullDevice device;
    auto target = device.createOffscreenTarget({8, 8});
    EnvironmentBuilder builder(device);
    Environment environment(device, grey(), 1.0f, "picture");

    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    const uint64_t before = device.stats().renderTexturePasses;
    builder.build(environment, *commands);
    CHECK(device.stats().renderTexturePasses == before + passesOfOneEnvironment);
    CHECK(environment.equirectGroup() != nullptr);
    target->endFrame();
}

TEST_CASE("an environment that is built already is not drawn again")
{
    Rhi::Null::NullDevice device;
    auto target = device.createOffscreenTarget({8, 8});
    EnvironmentBuilder builder(device);
    Environment environment(device, SkyDesc{}, "sky");

    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    builder.build(environment, *commands);
    const uint64_t passes = device.stats().renderTexturePasses;
    builder.build(environment, *commands);
    CHECK(device.stats().renderTexturePasses == passes);
    target->endFrame();
}

TEST_CASE("clearing a cube draws its six faces so that it can be read")
{
    Rhi::Null::NullDevice device;
    auto target = device.createOffscreenTarget({8, 8});
    EnvironmentBuilder builder(device);
    Rhi::RenderTextureDesc desc;
    desc.cube = true;
    desc.colorFormat = Rhi::Format::Rgba16Float;
    desc.extent = {1, 1};
    const auto cube = device.createRenderTexture(desc);

    Rhi::CommandList* commands = target->beginFrame();
    REQUIRE(commands != nullptr);
    const uint64_t before = device.stats().renderTexturePasses;
    builder.clear(*cube, *commands);
    CHECK(device.stats().renderTexturePasses == before + 6);
    target->endFrame();
}

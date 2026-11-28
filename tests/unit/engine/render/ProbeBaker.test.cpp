// Tests of ProbeBaker on the null backend: what a bake makes and refuses (the pictures a real GPU gives are in tests/api/LightProbes.test.cpp).
#include <doctest/doctest.h>

#include <cmath>
#include "fixtures/NullWorld.hpp"
#include "engine/render/ProbeBaker.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

TEST_CASE("the light of a byte of a bake is the light it stood for: black is nothing and 255 is 16 times white")
{
    CHECK(probeLightOf(0) == 0.0f);
    CHECK(probeLightOf(255) == doctest::Approx(16.0f));
    CHECK(probeLightOf(128) > probeLightOf(64));
    CHECK(probeLightOf(188) == doctest::Approx(Color::srgbToLinear(188.0f / 255.0f) * 16.0f));
}

TEST_CASE("a bake makes the picture of the probes of the size that the shader reads, and draws six pictures for every probe")
{
    World world;
    const EntityId camera = world.scene.createEntity("Camera");
    static_cast<void>(camera);
    LightProbeVolume volume;
    volume.countX = 3;
    volume.countY = 2;
    volume.countZ = 2;
    volume.size = {6.0f, 3.0f, 6.0f};
    const size_t frames = world.device.stats().frames;
    const HdrImage image = bakeProbes(world.device, world.assets, world.scene, volume, {0, 0, 0}, nullptr);
    CHECK(image.width == 18);
    CHECK(image.height == 4);
    CHECK(image.rgb.size() == 18u * 4u * 3u);
    CHECK(world.device.stats().frames - frames == 3u * 2u * 2u * 6u);
    for (const float value : image.rgb) {
        CHECK(std::isfinite(value));
        CHECK(value >= 0.0f);
    }
}

TEST_CASE("a volume that cannot be baked is refused with the reason, before anything is drawn")
{
    World world;
    LightProbeVolume volume;
    volume.countX = 1;
    const size_t frames = world.device.stats().frames;
    CHECK_THROWS_WITH_AS(static_cast<void>(bakeProbes(world.device, world.assets, world.scene, volume, {0, 0, 0}, nullptr)), doctest::Contains("not one that can be baked"), std::invalid_argument);
    volume = LightProbeVolume{};
    volume.size = {0.0f, 1.0f, 1.0f};
    CHECK_THROWS_AS(static_cast<void>(bakeProbes(world.device, world.assets, world.scene, volume, {0, 0, 0}, nullptr)), std::invalid_argument);
    CHECK(world.device.stats().frames == frames);
}

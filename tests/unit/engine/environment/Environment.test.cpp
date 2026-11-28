// Tests of Environment: the sky around a scene, its nine numbers of light, and its cubes.
#include <doctest/doctest.h>

#include <stdexcept>
#include "engine/environment/Environment.hpp"
#include "rhi/null/NullDevice.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    HdrImage uniformPicture(float r, float g, float b)
    {
        HdrImage image;
        image.width = 4;
        image.height = 2;
        for (int i = 0; i < 8; ++i) {
            image.rgb.push_back(r);
            image.rgb.push_back(g);
            image.rgb.push_back(b);
        }
        return image;
    }

} // namespace

TEST_CASE("an environment made from colours keeps them, and gives surfaces the light of its sky")
{
    Rhi::Null::NullDevice device;
    SkyDesc sky;
    sky.zenith = sky.horizon = sky.ground = {0.5f, 0.25f, 1.0f};
    const Environment environment(device, sky, "grey");
    CHECK(environment.name() == "grey");
    REQUIRE(environment.sky().has_value());
    CHECK(environment.equirect() == nullptr);
    CHECK_FALSE(environment.built());
    // A sky of one colour lights a surface with that colour, whichever way it faces: the constant term of the nine numbers, over the first basis function (0.282, so the number is the colour times 3.54).
    CHECK(environment.sh().terms[0].x == doctest::Approx(0.5f * 3.5449077f).epsilon(0.01));
    CHECK(environment.sh().terms[1].x == doctest::Approx(0.0f).epsilon(0.01));
}

TEST_CASE("an environment from a picture keeps it on the GPU and has its light")
{
    Rhi::Null::NullDevice device;
    const Environment environment(device, uniformPicture(2.0f, 2.0f, 2.0f), 0.5f, "picture");
    CHECK_FALSE(environment.sky().has_value());
    CHECK(environment.equirect() != nullptr);
    CHECK(environment.intensity() == 0.5f);
    CHECK(environment.sh().terms[0].y > 0.0f);
    CHECK(environment.bytes() > 4 * 2 * 4); // the picture and the cubes
}

TEST_CASE("an environment has a sky cube and a blurred cube with the sizes and levels the shaders expect")
{
    Rhi::Null::NullDevice device;
    const Environment environment(device, SkyDesc{}, "sky");
    CHECK(environment.skyCube().isCube());
    CHECK(environment.specularCube().isCube());
    CHECK(environment.skyCube().extent().width == environmentSkySize);
    CHECK(environment.specularCube().extent().width == environmentSpecularSize);
    CHECK(device.stats().renderTextures == 2);
}

TEST_CASE("a picture without pixels is refused")
{
    Rhi::Null::NullDevice device;
    HdrImage empty;
    CHECK_THROWS_AS(Environment(device, empty, 1.0f, "empty"), std::invalid_argument);
    HdrImage cut = uniformPicture(1, 1, 1);
    cut.rgb.pop_back();
    CHECK_THROWS_AS(Environment(device, cut, 1.0f, "cut"), std::invalid_argument);
}

TEST_CASE("an environment is built once")
{
    Rhi::Null::NullDevice device;
    Environment environment(device, SkyDesc{}, "sky");
    environment.markBuilt();
    CHECK(environment.built());
}

// Tests of ProbeMath: what a probe keeps and how it is made from pictures, with plain numbers.
#include <doctest/doctest.h>

#include <cmath>
#include <vector>
#include "engine/lighting/ProbeMath.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    // A picture of one colour, `size` by `size`.
    std::vector<float> flat(uint32_t size, const Vec3& color)
    {
        std::vector<float> rgb(static_cast<size_t>(size) * size * 3);
        for (size_t i = 0; i < rgb.size(); i += 3) {
            rgb[i] = color.x;
            rgb[i + 1] = color.y;
            rgb[i + 2] = color.z;
        }
        return rgb;
    }

    // All six faces of a probe that sees `color` everywhere.
    AmbientCube everywhere(const Vec3& color)
    {
        AmbientCube cube;
        const std::vector<float> picture = flat(probeCaptureSize, color);
        for (uint32_t face = 0; face < 6; ++face) accumulateProbeFace(cube, face, picture.data(), probeCaptureSize);
        return cube;
    }

} // namespace

TEST_CASE("the six faces look along the six axes with an up that is across them, and the directions of the pictures are all different")
{
    for (uint32_t face = 0; face < 6; ++face) {
        const ProbeFaceView view = probeFaceView(face);
        CHECK(length(view.forward) == doctest::Approx(1.0f));
        CHECK(length(view.up) == doctest::Approx(1.0f));
        CHECK(dot(view.forward, view.up) == doctest::Approx(0.0f));
    }
    CHECK(probeFaceView(0).forward.x == 1.0f);
    CHECK(probeFaceView(1).forward.x == -1.0f);
    CHECK(probeFaceView(2).forward.y == 1.0f);
    CHECK(probeFaceView(3).forward.y == -1.0f);
    CHECK(probeFaceView(4).forward.z == 1.0f);
    CHECK(probeFaceView(5).forward.z == -1.0f);
    CHECK_THROWS_AS(static_cast<void>(probeFaceView(6)), std::out_of_range);
}

TEST_CASE("a probe that sees the same light everywhere gives that light to a surface that faces any way")
{
    const AmbientCube cube = everywhere({0.8f, 0.4f, 0.1f});
    for (const Vec3& normal : {Vec3{1, 0, 0}, Vec3{0, -1, 0}, normalize(Vec3{1, 1, 1}), normalize(Vec3{-0.3f, 0.8f, -0.5f})}) {
        const Vec3 light = sampleAmbientCube(cube, normal);
        CHECK(light.x == doctest::Approx(0.8f).epsilon(0.01));
        CHECK(light.y == doctest::Approx(0.4f).epsilon(0.01));
        CHECK(light.z == doctest::Approx(0.1f).epsilon(0.01));
    }
}

TEST_CASE("light that comes from one side is given to the surfaces that face it, and not to the ones that face away")
{
    // Light only in the pictures that look up and sideways (+X): the pixels of the other faces are dark.
    AmbientCube cube;
    const std::vector<float> bright = flat(probeCaptureSize, {1.0f, 1.0f, 1.0f});
    const std::vector<float> dark = flat(probeCaptureSize, {0.0f, 0.0f, 0.0f});
    for (uint32_t face = 0; face < 6; ++face) accumulateProbeFace(cube, face, (face == 2 ? bright : dark).data(), probeCaptureSize); // only the upward picture
    CHECK(sampleAmbientCube(cube, {0, 1, 0}).x > 0.4f);        // a floor looking up at it
    CHECK(sampleAmbientCube(cube, {0, -1, 0}).x == doctest::Approx(0.0f).epsilon(1e-4)); // a ceiling facing away
    CHECK(sampleAmbientCube(cube, {0, 1, 0}).x > sampleAmbientCube(cube, normalize(Vec3{1, 1, 0})).x); // less to a wall
}

TEST_CASE("the pixels' solid angles add up to the whole sphere over the six faces")
{
    // A picture that is 1 everywhere, weighted by cosine over the sphere, is pi: the cube is 1 for every face.
    const AmbientCube cube = everywhere({1.0f, 1.0f, 1.0f});
    for (const Vec3& face : cube.faces) CHECK(face.x == doctest::Approx(1.0f).epsilon(0.005));
}

TEST_CASE("a bright patch in a picture lands in the face its direction is nearest, and on the right side")
{
    // A bright pixel at the middle of the +X picture is the direction +X: only the +X face of the cube gets it.
    AmbientCube cube;
    std::vector<float> picture = flat(probeCaptureSize, {0.0f, 0.0f, 0.0f});
    const size_t middle = (static_cast<size_t>(probeCaptureSize / 2) * probeCaptureSize + probeCaptureSize / 2) * 3;
    picture[middle] = picture[middle + 1] = picture[middle + 2] = 1000.0f;
    accumulateProbeFace(cube, 0, picture.data(), probeCaptureSize);
    CHECK(cube.faces[0].x > 0.0f);
    CHECK(cube.faces[1].x == 0.0f);
    CHECK(cube.faces[2].x < cube.faces[0].x * 0.01f);
    // A pixel at the right edge of the +X picture: the camera that looks along +X with +Y up has +Z... on its right (forward x up): that direction is -Z, so it gives -Z more than +Z.
    AmbientCube side;
    std::vector<float> edge = flat(probeCaptureSize, {0.0f, 0.0f, 0.0f});
    const size_t right = (static_cast<size_t>(probeCaptureSize / 2) * probeCaptureSize + probeCaptureSize - 1) * 3;
    edge[right] = 1000.0f;
    accumulateProbeFace(side, 0, edge.data(), probeCaptureSize);
    const Vec3 forward = probeFaceView(0).forward;
    const Vec3 toTheRight = cross(forward, probeFaceView(0).up);
    const size_t positive = toTheRight.z > 0.0f ? 4 : 5;
    const size_t negative = toTheRight.z > 0.0f ? 5 : 4;
    CHECK(side.faces[positive].x > side.faces[negative].x);
}

TEST_CASE("a volume can be baked when it has a size and at least two probes on every axis, and not more than the limit together")
{
    LightProbeVolume volume;
    CHECK(isValidVolume(volume));
    CHECK(probeCount(volume) == 5ull * 3ull * 5ull);
    volume.countX = 1;
    CHECK_FALSE(isValidVolume(volume));
    volume = LightProbeVolume{};
    volume.size = {0.0f, 5.0f, 5.0f};
    CHECK_FALSE(isValidVolume(volume));
    volume.size = {std::numeric_limits<float>::quiet_NaN(), 5.0f, 5.0f};
    CHECK_FALSE(isValidVolume(volume));
    volume = LightProbeVolume{};
    volume.countX = volume.countY = volume.countZ = 17; // 4913 probes
    CHECK_FALSE(isValidVolume(volume));
    volume.countX = volume.countY = volume.countZ = 16; // 4096
    CHECK(isValidVolume(volume));
    volume.countX = 4000000000u; // the product does not wrap
    CHECK_FALSE(isValidVolume(volume));
}

TEST_CASE("probes are on a grid from one corner of the box to the other, both included, around the volume's middle")
{
    LightProbeVolume volume;
    volume.size = {8.0f, 4.0f, 2.0f};
    volume.countX = 5;
    volume.countY = 3;
    volume.countZ = 2;
    const Vec3 center{10.0f, 0.0f, -5.0f};
    const Vec3 first = probePosition(volume, center, 0, 0, 0);
    const Vec3 last = probePosition(volume, center, 4, 2, 1);
    CHECK(first.x == doctest::Approx(6.0f));
    CHECK(first.y == doctest::Approx(-2.0f));
    CHECK(first.z == doctest::Approx(-6.0f));
    CHECK(last.x == doctest::Approx(14.0f));
    CHECK(last.y == doctest::Approx(2.0f));
    CHECK(last.z == doctest::Approx(-4.0f));
    CHECK(probePosition(volume, center, 2, 1, 0).x == doctest::Approx(10.0f)); // the middle probe is in the middle
}

TEST_CASE("the picture of the probes has six texels a probe, in the rows the shader looks in")
{
    LightProbeVolume volume;
    volume.countX = 3;
    volume.countY = 2;
    volume.countZ = 2;
    const ProbeImageSize size = probeImageSize(volume);
    CHECK(size.width == 18);
    CHECK(size.height == 4);
    std::vector<AmbientCube> cubes(probeCount(volume));
    for (size_t i = 0; i < cubes.size(); ++i) for (size_t face = 0; face < 6; ++face) cubes[i].faces[face] = {static_cast<float>(i), static_cast<float>(face), 0.0f};
    const HdrImage image = probeImage(volume, cubes);
    REQUIRE(image.width == 18);
    REQUIRE(image.height == 4);
    // Probe (x = 2, y = 1, z = 1) is the cube number 2 + 3 * (1 + 2 * 1) = 11, at the texels 12 to 17 of the row 1 + 2 * 1 = 3.
    for (uint32_t face = 0; face < 6; ++face) {
        const size_t texel = (3u * image.width + 12u + face) * 3;
        CHECK(image.rgb[texel] == 11.0f);
        CHECK(image.rgb[texel + 1] == static_cast<float>(face));
    }
    CHECK_THROWS_AS(static_cast<void>(probeImage(volume, {})), std::invalid_argument); // not a cube for every probe
    volume.countX = 1;
    CHECK_THROWS_AS(static_cast<void>(probeImage(volume, cubes)), std::invalid_argument);
}

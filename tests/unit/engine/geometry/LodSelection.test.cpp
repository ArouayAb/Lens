// Tests of the choice of a level of detail: the coarsest level whose error stays under the allowed pixels, the full mesh when the levels are off or nothing is known, and the way it moves with distance.
#include <doctest/doctest.h>

#include <cmath>
#include <vector>
#include "engine/geometry/LodSelection.hpp"

using namespace Lens::Internal;

namespace {
    const std::vector<float> errors = {0.0f, 0.002f, 0.01f, 0.05f}; // a share of the radius
}

TEST_CASE("up close the full mesh is drawn, and the coarser levels take over one by one as it goes away")
{
    const float ppm = pixelsPerMetre(1.0f, 1080.0f); // about 987 pixels for a metre at a metre
    // A mesh of radius 1 m: its errors are 0.002, 0.01 and 0.05 m. At d metres they cover error * 987 / d pixels.
    CHECK(selectLodLevel(errors, 1.0f, 1.0f, ppm, 1.0f) == 0);   // 1.97, 9.9 and 49 pixels: none fits one pixel
    CHECK(selectLodLevel(errors, 1.0f, 3.0f, ppm, 1.0f) == 1);   // 0.66 pixels for the first
    CHECK(selectLodLevel(errors, 1.0f, 12.0f, ppm, 1.0f) == 2);  // 0.82 for the second
    CHECK(selectLodLevel(errors, 1.0f, 60.0f, ppm, 1.0f) == 3);  // 0.82 for the coarsest
    CHECK(selectLodLevel(errors, 1.0f, 100000.0f, ppm, 1.0f) == 3);
}

TEST_CASE("the level never gets finer as the mesh goes away, and a bigger mesh keeps its detail farther")
{
    const float ppm = pixelsPerMetre(1.0f, 1080.0f);
    size_t last = 0;
    for (float distance = 0.5f; distance < 500.0f; distance *= 1.05f) {
        const size_t level = selectLodLevel(errors, 1.0f, distance, ppm, 1.0f);
        CHECK(level >= last);
        last = level;
    }
    CHECK(selectLodLevel(errors, 10.0f, 30.0f, ppm, 1.0f) <= selectLodLevel(errors, 1.0f, 30.0f, ppm, 1.0f));
}

TEST_CASE("allowing more pixels of error gives coarser levels, and a taller picture or a narrower view gives finer ones")
{
    const float ppm = pixelsPerMetre(1.0f, 1080.0f);
    CHECK(selectLodLevel(errors, 1.0f, 12.0f, ppm, 3.0f) >= selectLodLevel(errors, 1.0f, 12.0f, ppm, 1.0f));
    CHECK(selectLodLevel(errors, 1.0f, 12.0f, pixelsPerMetre(1.0f, 2160.0f), 1.0f) <= selectLodLevel(errors, 1.0f, 12.0f, ppm, 1.0f));
    CHECK(selectLodLevel(errors, 1.0f, 12.0f, pixelsPerMetre(0.3f, 1080.0f), 1.0f) <= selectLodLevel(errors, 1.0f, 12.0f, ppm, 1.0f));
}

TEST_CASE("with the levels off, with one level, or with nothing sensible to go by, it is the full mesh")
{
    const float ppm = pixelsPerMetre(1.0f, 1080.0f);
    CHECK(selectLodLevel(errors, 1.0f, 1000.0f, ppm, 0.0f) == 0);
    CHECK(selectLodLevel(errors, 1.0f, 1000.0f, ppm, -1.0f) == 0);
    CHECK(selectLodLevel(std::vector<float>{0.0f}, 1.0f, 1000.0f, ppm, 1.0f) == 0);
    CHECK(selectLodLevel({}, 1.0f, 1000.0f, ppm, 1.0f) == 0);
    CHECK(selectLodLevel(errors, 1.0f, 0.0f, ppm, 1.0f) == 0);
    CHECK(selectLodLevel(errors, 1.0f, -5.0f, ppm, 1.0f) == 0);
    CHECK(selectLodLevel(errors, 0.0f, 100.0f, ppm, 1.0f) == 0);
    CHECK(selectLodLevel(errors, 1.0f, 100.0f, 0.0f, 1.0f) == 0);
    CHECK(selectLodLevel(errors, 1.0f, std::nanf(""), ppm, 1.0f) == 0);
    CHECK(pixelsPerMetre(0.0f, 1080.0f) == 0.0f);
}

TEST_CASE("the pixels of a metre follow the field of view: a quarter turn of view is as tall as the picture's half height")
{
    CHECK(pixelsPerMetre(1.5707964f, 1000.0f) == doctest::Approx(500.0f).epsilon(1e-4)); // 90 degrees: tan(45) = 1
}

TEST_CASE("a level fades in over the band above its limit: nothing before it, all of it at the limit, and the level before is drawn until then")
{
    const std::vector<float> two = {0.0f, 0.01f}; // one coarser level, 0.01 of the radius
    const float ppm = pixelsPerMetre(1.0f, 1080.0f);
    // With a radius of 1 m and 1 allowed pixel, the level's error covers 9.88 / d pixels: the limit is reached at 9.88 m, the fade starts at 6.59 m (1.5 pixels).
    const LodChoice near = selectLod(two, 1.0f, 5.0f, ppm, 1.0f);   // 1.98 pixels: too fine to start
    CHECK(near.level == 0);
    CHECK_FALSE(near.fading());
    const LodChoice start = selectLod(two, 1.0f, 6.0f, ppm, 1.0f);  // 1.65 pixels: not started
    CHECK_FALSE(start.fading());
    const LodChoice middle = selectLod(two, 1.0f, 7.9f, ppm, 1.0f); // 1.25 pixels: halfway
    CHECK(middle.level == 0);
    CHECK(middle.next == 1);
    CHECK(middle.weight == doctest::Approx(0.5f).epsilon(0.03));
    const LodChoice end = selectLod(two, 1.0f, 10.0f, ppm, 1.0f);
    CHECK(end.level == 1); // at the limit it is the level itself
    CHECK_FALSE(end.fading());
    CHECK(end.weight == 0.0f);
}

TEST_CASE("the weight rises smoothly as the thing goes away, and the full mesh never fades when levels are off")
{
    const std::vector<float> two = {0.0f, 0.01f};
    const float ppm = pixelsPerMetre(1.0f, 1080.0f);
    float last = -1.0f;
    for (float d = 6.7f; d < 9.8f; d += 0.05f) {
        const LodChoice c = selectLod(two, 1.0f, d, ppm, 1.0f);
        REQUIRE(c.fading());
        CHECK(c.weight >= last);
        CHECK(c.weight > 0.0f);
        CHECK(c.weight < 1.0f);
        last = c.weight;
    }
    CHECK_FALSE(selectLod(two, 1.0f, 8.0f, ppm, 0.0f).fading());
    CHECK_FALSE(selectLod({}, 1.0f, 8.0f, ppm, 1.0f).fading());
    CHECK_FALSE(selectLod(errors, 1.0f, 1e6f, ppm, 1.0f).fading()); // the coarsest level has no next
}

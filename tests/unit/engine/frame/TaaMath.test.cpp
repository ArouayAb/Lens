// Tests of TaaMath: the shifts of temporal anti-aliasing and the matrices it needs.
#include <doctest/doctest.h>

#include <set>
#include <utility>
#include "engine/frame/TaaMath.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("the shifts stay inside a pixel, differ from each other, and the sequence repeats")
{
    std::set<std::pair<float, float>> seen;
    for (uint32_t i = 0; i < taaSequenceLength; ++i) {
        const Vec2 shift = taaJitter(i);
        CHECK(shift.x > -0.5f);
        CHECK(shift.x < 0.5f);
        CHECK(shift.y > -0.5f);
        CHECK(shift.y < 0.5f);
        seen.insert({shift.x, shift.y});
        CHECK(taaJitter(i + taaSequenceLength).x == taaJitter(i).x);
    }
    CHECK(seen.size() == taaSequenceLength);
}

TEST_CASE("the shifts average to the middle of the pixel, so the picture is not pulled to a side")
{
    float x = 0.0f;
    float y = 0.0f;
    for (uint32_t i = 0; i < taaSequenceLength; ++i) {
        x += taaJitter(i).x;
        y += taaJitter(i).y;
    }
    CHECK(x / static_cast<float>(taaSequenceLength) == doctest::Approx(0.0f).epsilon(0.1).scale(1.0));
    CHECK(y / static_cast<float>(taaSequenceLength) == doctest::Approx(0.0f).epsilon(0.1).scale(1.0));
}

TEST_CASE("a point straight ahead of the camera lands the shift away from the middle, whatever its distance")
{
    const Mat4 projection = Mat4::perspective(Angle::degrees(60.0f), 16.0f / 9.0f, 0.1f, 100.0f);
    const Mat4 moved = jitteredProjection(projection, {0.5f, -0.25f}, 1280, 720);
    for (const float distance : {1.0f, 5.0f, 50.0f}) {
        const Vec4 clip = moved * Vec4(0.0f, 0.0f, -distance, 1.0f);
        CHECK(clip.x / clip.w == doctest::Approx(0.5f * 2.0f / 1280.0f));
        CHECK(clip.y / clip.w == doctest::Approx(-0.25f * 2.0f / 720.0f));
    }
    const Vec4 plain = projection * Vec4(0.0f, 0.0f, -5.0f, 1.0f);
    CHECK(plain.x / plain.w == doctest::Approx(0.0f));
}

TEST_CASE("no shift is the same projection, and the depth does not change with a shift")
{
    const Mat4 projection = Mat4::perspective(Angle::degrees(50.0f), 1.5f, 0.1f, 80.0f);
    const Mat4 same = jitteredProjection(projection, {0.0f, 0.0f}, 100, 100);
    const Mat4 moved = jitteredProjection(projection, {0.3f, 0.2f}, 100, 100);
    const Vec4 point(1.0f, 2.0f, -7.0f, 1.0f);
    const Vec4 a = projection * point;
    const Vec4 b = same * point;
    const Vec4 c = moved * point;
    CHECK(b.x == doctest::Approx(a.x));
    CHECK(c.z == doctest::Approx(a.z));
    CHECK(c.w == doctest::Approx(a.w));
}

TEST_CASE("a point seen by an unmoved camera reprojects to where it was")
{
    const Mat4 projection = Mat4::perspective(Angle::degrees(60.0f), 1.0f, 0.1f, 100.0f);
    const Mat4 view = Mat4::lookAt({1.0f, 2.0f, 5.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
    const Mat4 same = reprojection(projection * view, view);
    const Vec4 inCamera(0.3f, -0.2f, -4.0f, 1.0f);
    const Vec4 now = projection * inCamera;
    const Vec4 before = same * inCamera;
    CHECK(before.x / before.w == doctest::Approx(now.x / now.w));
    CHECK(before.y / before.w == doctest::Approx(now.y / now.w));
}

TEST_CASE("a camera that moved right sees a fixed point further left than it did")
{
    const Mat4 projection = Mat4::perspective(Angle::degrees(60.0f), 1.0f, 0.1f, 100.0f);
    const Mat4 before = Mat4::lookAt({0.0f, 0.0f, 5.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
    const Mat4 after = Mat4::lookAt({1.0f, 0.0f, 5.0f}, {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f});
    // The point at the origin: in the camera space of `after` it is one unit to the left, five ahead.
    const Vec4 inCamera(-1.0f, 0.0f, -5.0f, 1.0f);
    const Vec4 then = reprojection(projection * before, after) * inCamera;
    CHECK(then.x / then.w == doctest::Approx(0.0f).scale(1.0)); // it was at the middle of the old picture
}

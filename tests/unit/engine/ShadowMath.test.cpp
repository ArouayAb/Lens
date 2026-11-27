// Tests of ShadowMath: the boxes of the world and how a light's view is fitted around them, with plain numbers.
#include <doctest/doctest.h>

#include <lens/Components.hpp>
#include "engine/ShadowMath.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    // Where the shadow map puts a world point: x and y in -1..1 across the map, z the depth from 0 (near) to 1 (far).
    Vec3 inLightView(const DirectionalShadow& shadow, const Vec3& point)
    {
        const Vec4 clip = shadow.viewProjection * Vec4{point.x, point.y, point.z, 1.0f};
        return {clip.x / clip.w, clip.y / clip.w, clip.z / clip.w};
    }

    Bounds box(float half)
    {
        Bounds bounds;
        bounds.include(Vec3{-half, -half, -half});
        bounds.include(Vec3{half, half, half});
        return bounds;
    }

} // namespace

TEST_CASE("bounds start empty, grow with points and boxes, and know their centre and radius")
{
    Bounds bounds;
    CHECK(bounds.empty());
    CHECK(bounds.radius() == 0.0f);

    bounds.include(Vec3{1.0f, 2.0f, 3.0f});
    CHECK_FALSE(bounds.empty());
    bounds.include(Vec3{3.0f, 2.0f, 7.0f});
    CHECK(bounds.min == Vec3{1.0f, 2.0f, 3.0f});
    CHECK(bounds.max == Vec3{3.0f, 2.0f, 7.0f});
    CHECK(bounds.center() == Vec3{2.0f, 2.0f, 5.0f});
    CHECK(bounds.radius() == doctest::Approx(std::sqrt(4.0f + 0.0f + 16.0f) * 0.5f));

    Bounds other;
    other.include(Vec3{-1.0f, 0.0f, 0.0f});
    bounds.include(other);
    CHECK(bounds.min.x == -1.0f);
    bounds.include(Bounds{}); // an empty box adds nothing
    CHECK(bounds.min.x == -1.0f);
    CHECK(bounds.max.x == 3.0f);
}

TEST_CASE("a box in an object's space becomes the box of its placed corners")
{
    const Vec3 lo{-1.0f, -1.0f, -1.0f};
    const Vec3 hi{1.0f, 1.0f, 1.0f};
    const Bounds moved = transformBounds(lo, hi, Mat4::translation({10.0f, 0.0f, 0.0f}));
    CHECK(moved.min.x == doctest::Approx(9.0f));
    CHECK(moved.max.x == doctest::Approx(11.0f));
    CHECK(moved.min.y == doctest::Approx(-1.0f));

    const Bounds scaled = transformBounds(lo, hi, Mat4::scaling(Vec3{3.0f, 1.0f, 2.0f}));
    CHECK(scaled.max.x == doctest::Approx(3.0f));
    CHECK(scaled.max.z == doctest::Approx(2.0f));

    // A quarter turn about Y swaps the x and z extents of a long box.
    const Bounds turned = transformBounds({-4.0f, -1.0f, -1.0f}, {4.0f, 1.0f, 1.0f}, Mat4::rotation(Quat::angleAxis(Angle::degrees(90.0f), Vec3::unitY())));
    CHECK(turned.max.z == doctest::Approx(4.0f).epsilon(1e-4));
    CHECK(turned.max.x == doctest::Approx(1.0f).epsilon(1e-4));
}

TEST_CASE("everything inside the casters is inside the light's view, between the near and the far depth")
{
    const Bounds casters = box(5.0f);
    for (const Vec3 direction : {Vec3{0.0f, -1.0f, 0.0f}, Vec3{-0.5f, -1.0f, -0.3f}, Vec3{1.0f, 0.0f, 0.0f}, Vec3{0.0f, 1.0f, 0.0f}}) {
        const DirectionalShadow shadow = fitDirectionalShadow(casters, direction, 1024);
        for (int corner = 0; corner < 8; ++corner) {
            const Vec3 point{(corner & 1) != 0 ? 5.0f : -5.0f, (corner & 2) != 0 ? 5.0f : -5.0f, (corner & 4) != 0 ? 5.0f : -5.0f};
            const Vec3 mapped = inLightView(shadow, point);
            INFO("light " << direction.x << " " << direction.y << " " << direction.z << ", corner " << corner);
            CHECK(mapped.x >= -1.0001f);
            CHECK(mapped.x <= 1.0001f);
            CHECK(mapped.y >= -1.0001f);
            CHECK(mapped.y <= 1.0001f);
            CHECK(mapped.z >= -0.0001f);
            CHECK(mapped.z <= 1.0001f);
        }
    }
}

TEST_CASE("the centre of the casters is in the middle of the view and halfway in depth, and light that is further along has more depth")
{
    const Bounds casters = box(5.0f);
    const DirectionalShadow shadow = fitDirectionalShadow(casters, {0.0f, -1.0f, 0.0f}, 2048);
    const Vec3 middle = inLightView(shadow, {0.0f, 0.0f, 0.0f});
    CHECK(middle.x == doctest::Approx(0.0f).epsilon(1e-3));
    CHECK(middle.y == doctest::Approx(0.0f).epsilon(1e-3));
    CHECK(middle.z == doctest::Approx(0.5f).epsilon(1e-3));
    CHECK(inLightView(shadow, {0.0f, 3.0f, 0.0f}).z < inLightView(shadow, {0.0f, -3.0f, 0.0f}).z); // the light shines down: higher is nearer
}

TEST_CASE("the size of a pixel, the bias and the offset follow the resolution of the map")
{
    const Bounds casters = box(5.0f);
    const float radius = casters.radius();
    const DirectionalShadow coarse = fitDirectionalShadow(casters, {0.0f, -1.0f, 0.0f}, 512);
    const DirectionalShadow fine = fitDirectionalShadow(casters, {0.0f, -1.0f, 0.0f}, 2048);
    CHECK(coarse.texelWorldSize == doctest::Approx(2.0f * radius / 512.0f));
    CHECK(fine.texelWorldSize == doctest::Approx(coarse.texelWorldSize / 4.0f));
    CHECK(fine.normalOffset == doctest::Approx(coarse.normalOffset / 4.0f));
    CHECK(fine.depthBias == doctest::Approx(coarse.depthBias / 4.0f));
    CHECK(coarse.normalOffset > 0.0f);
    CHECK(coarse.depthBias > 0.0f);
}

TEST_CASE("a small move of the casters does not move the shadow map, and a whole pixel does")
{
    const float radius = box(5.0f).radius();
    const float texel = 2.0f * radius / 1024.0f;
    const auto shifted = [&](float x) {
        Bounds casters = box(5.0f);
        casters.min.x += x;
        casters.max.x += x;
        return fitDirectionalShadow(casters, {0.0f, -1.0f, 0.0f}, 1024);
    };
    const DirectionalShadow base = shifted(0.0f);
    const DirectionalShadow nudged = shifted(texel * 0.25f);
    for (size_t column = 0; column < 4; ++column) {
        CHECK(nudged.viewProjection[column].x == doctest::Approx(base.viewProjection[column].x).epsilon(1e-5));
        CHECK(nudged.viewProjection[column].w == doctest::Approx(base.viewProjection[column].w).epsilon(1e-5));
    }
    const DirectionalShadow whole = shifted(texel * 3.0f);
    CHECK(whole.viewProjection[3].x != doctest::Approx(base.viewProjection[3].x).epsilon(1e-5)); // the map moved, by whole pixels
}

TEST_CASE("without casters, a direction, or a size there is nothing to fit, and the view is the identity")
{
    const DirectionalShadow none = fitDirectionalShadow(Bounds{}, {0.0f, -1.0f, 0.0f}, 1024);
    CHECK(none.texelWorldSize == 0.0f);
    CHECK(none.viewProjection[0].x == 1.0f);
    CHECK(fitDirectionalShadow(box(1.0f), {0.0f, 0.0f, 0.0f}, 1024).texelWorldSize == 0.0f);
    CHECK(fitDirectionalShadow(box(1.0f), {0.0f, -1.0f, 0.0f}, 0).texelWorldSize == 0.0f);
}

TEST_CASE("the box of a transformed box is the same as the box of its eight transformed corners, for any placement")
{
    uint32_t state = 5u;
    const auto random = [&state](float low, float high) {
        state = state * 1664525u + 1013904223u;
        return low + (high - low) * static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
    };
    for (int i = 0; i < 500; ++i) {
        Transform transform;
        transform.position = {random(-50, 50), random(-50, 50), random(-50, 50)};
        transform.rotation = Quat::angleAxis(Angle::radians(random(-6.3f, 6.3f)), normalize(Vec3{random(-1, 1), random(-1, 1), random(-1, 1)} + Vec3{0.01f, 0.0f, 0.0f}));
        transform.scale = {random(-4, 4), random(0.1f, 4), random(-4, 4)}; // also mirrored
        const Vec3 localMin{random(-5, 0), random(-5, 0), random(-5, 0)};
        const Vec3 localMax{random(0, 5), random(0, 5), random(0, 5)};
        const Mat4 model = transform.matrix();

        Bounds corners; // the eight corners, one by one
        for (int corner = 0; corner < 8; ++corner) {
            const Vec3 local{(corner & 1) != 0 ? localMax.x : localMin.x, (corner & 2) != 0 ? localMax.y : localMin.y, (corner & 4) != 0 ? localMax.z : localMin.z};
            corners.include((model * Vec4{local.x, local.y, local.z, 1.0f}).xyz());
        }
        const Bounds fast = transformBounds(localMin, localMax, model);
        CHECK(fast.min.x == doctest::Approx(corners.min.x).epsilon(1e-4).scale(10.0));
        CHECK(fast.min.y == doctest::Approx(corners.min.y).epsilon(1e-4).scale(10.0));
        CHECK(fast.min.z == doctest::Approx(corners.min.z).epsilon(1e-4).scale(10.0));
        CHECK(fast.max.x == doctest::Approx(corners.max.x).epsilon(1e-4).scale(10.0));
        CHECK(fast.max.y == doctest::Approx(corners.max.y).epsilon(1e-4).scale(10.0));
        CHECK(fast.max.z == doctest::Approx(corners.max.z).epsilon(1e-4).scale(10.0));
    }
}

// Tests of ShadowMath: the boxes of the world, how the camera's view is cut into slices, and how a light's view is fitted around a slice, with plain numbers.
#include <doctest/doctest.h>

#include <cmath>
#include <lens/scene/Components.hpp>
#include "engine/geometry/ShadowMath.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    // Where the shadow map puts a world point: x and y in -1..1 across the map, z the depth from 0 (near) to 1 (far).
    Vec3 inLightView(const ShadowCascade& shadow, const Vec3& point)
    {
        const Vec4 clip = shadow.viewProjection * Vec4{point.x, point.y, point.z, 1.0f};
        return {clip.x / clip.w, clip.y / clip.w, clip.z / clip.w};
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

namespace {

    // A sphere of radius 5 at the origin: what a slice looks like to the light.
    SliceSphere sphereAt(const Vec3& center, float radius) { return {center, radius}; }

    // A camera at `position` looking down -z (the view matrix of the engine's cameras), 60 degrees opening, the shape of a wide screen.
    ShadowCamera cameraAt(const Vec3& position, const Vec3& target = {0.0f, 0.0f, -100.0f})
    {
        ShadowCamera camera;
        camera.view = Mat4::lookAt(position, target, {0.0f, 1.0f, 0.0f});
        camera.tanHalfFovY = std::tan(Angle::degrees(60.0f).radians() * 0.5f);
        camera.aspect = 16.0f / 9.0f;
        camera.nearPlane = 0.1f;
        camera.farPlane = 200.0f;
        return camera;
    }

} // namespace

TEST_CASE("everything inside the sphere of a slice is inside the light's view, between the near and the far depth")
{
    const SliceSphere slice = sphereAt({0.0f, 0.0f, 0.0f}, 5.0f);
    for (const Vec3 direction : {Vec3{0.0f, -1.0f, 0.0f}, Vec3{-0.5f, -1.0f, -0.3f}, Vec3{1.0f, 0.0f, 0.0f}, Vec3{0.0f, 1.0f, 0.0f}}) {
        const ShadowCascade shadow = fitCascade(slice, Bounds{}, direction, 1024);
        for (int sample = 0; sample < 26; ++sample) { // the points of the sphere in 26 directions
            const Vec3 offset = normalize(Vec3{static_cast<float>(sample % 3) - 1.0f, static_cast<float>((sample / 3) % 3) - 1.0f, static_cast<float>(sample / 9) - 1.0f} + Vec3{0.001f, 0.002f, 0.003f});
            const Vec3 mapped = inLightView(shadow, offset * 4.9f); // a little inside: the centre moves by up to a pixel
            INFO("light " << direction.x << " " << direction.y << " " << direction.z << ", sample " << sample);
            CHECK(mapped.x >= -1.0001f);
            CHECK(mapped.x <= 1.0001f);
            CHECK(mapped.y >= -1.0001f);
            CHECK(mapped.y <= 1.0001f);
            CHECK(mapped.z >= -0.0001f);
            CHECK(mapped.z <= 1.0001f);
        }
    }
}

TEST_CASE("the centre of the slice is in the middle of the view and halfway in depth, and light that is further along has more depth")
{
    const ShadowCascade shadow = fitCascade(sphereAt({0.0f, 0.0f, 0.0f}, 5.0f), Bounds{}, {0.0f, -1.0f, 0.0f}, 2048);
    const Vec3 middle = inLightView(shadow, {0.0f, 0.0f, 0.0f});
    CHECK(middle.x == doctest::Approx(0.0f).epsilon(1e-3));
    CHECK(middle.y == doctest::Approx(0.0f).epsilon(1e-3));
    CHECK(middle.z == doctest::Approx(0.5f).epsilon(1e-3));
    CHECK(inLightView(shadow, {0.0f, 3.0f, 0.0f}).z < inLightView(shadow, {0.0f, -3.0f, 0.0f}).z); // the light shines down: higher is nearer
}

TEST_CASE("casters between the slice and the light are inside the depth range, and the range does not grow for casters behind it")
{
    const SliceSphere slice = sphereAt({0.0f, 0.0f, 0.0f}, 5.0f);
    Bounds tall; // a tower high above the slice, toward the sun
    tall.include(Vec3{-1.0f, 30.0f, -1.0f});
    tall.include(Vec3{1.0f, 40.0f, 1.0f});
    const ShadowCascade without = fitCascade(slice, Bounds{}, {0.0f, -1.0f, 0.0f}, 1024);
    const ShadowCascade with = fitCascade(slice, tall, {0.0f, -1.0f, 0.0f}, 1024);
    const Vec3 top = inLightView(with, {0.0f, 40.0f, 0.0f});
    CHECK(top.z >= -0.0001f); // the tower is in front of the near plane
    CHECK(top.z < 0.01f);
    CHECK(with.depthBias < without.depthBias); // the same two pixels of depth are a smaller part of a deeper range

    Bounds below; // a floor far under the slice, away from the sun: it cannot shadow the slice
    below.include(Vec3{-50.0f, -80.0f, -50.0f});
    below.include(Vec3{50.0f, -79.0f, 50.0f});
    const ShadowCascade behind = fitCascade(slice, below, {0.0f, -1.0f, 0.0f}, 1024);
    CHECK(behind.depthBias == doctest::Approx(without.depthBias));
}

TEST_CASE("the size of a pixel, the bias and the offset follow the resolution of the cascade")
{
    const SliceSphere slice = sphereAt({0.0f, 0.0f, 0.0f}, 5.0f);
    const ShadowCascade coarse = fitCascade(slice, Bounds{}, {0.0f, -1.0f, 0.0f}, 512);
    const ShadowCascade fine = fitCascade(slice, Bounds{}, {0.0f, -1.0f, 0.0f}, 2048);
    CHECK(coarse.texelWorldSize == doctest::Approx(2.0f * 5.0f / 512.0f));
    CHECK(fine.texelWorldSize == doctest::Approx(coarse.texelWorldSize / 4.0f));
    CHECK(fine.normalOffset == doctest::Approx(coarse.normalOffset / 4.0f));
    CHECK(fine.depthBias == doctest::Approx(coarse.depthBias / 4.0f));
    CHECK(coarse.normalOffset > 0.0f);
    CHECK(coarse.depthBias > 0.0f);
}

TEST_CASE("a small move of the slice does not move the shadow map, and a whole pixel does")
{
    const float texel = 2.0f * 5.0f / 1024.0f;
    const auto shifted = [&](float x) { return fitCascade(sphereAt({x, 0.0f, 0.0f}, 5.0f), Bounds{}, {0.0f, -1.0f, 0.0f}, 1024); };
    const ShadowCascade base = shifted(0.0f);
    const ShadowCascade nudged = shifted(texel * 0.25f);
    for (size_t column = 0; column < 4; ++column) {
        CHECK(nudged.viewProjection[column].x == doctest::Approx(base.viewProjection[column].x).epsilon(1e-5));
        CHECK(nudged.viewProjection[column].w == doctest::Approx(base.viewProjection[column].w).epsilon(1e-5));
    }
    const ShadowCascade whole = shifted(texel * 3.0f);
    CHECK(whole.viewProjection[3].x != doctest::Approx(base.viewProjection[3].x).epsilon(1e-5)); // the map moved, by whole pixels
}

TEST_CASE("without a slice, a direction, or a size there is nothing to fit, and the view is the identity")
{
    const ShadowCascade none = fitCascade(sphereAt({0.0f, 0.0f, 0.0f}, 0.0f), Bounds{}, {0.0f, -1.0f, 0.0f}, 1024);
    CHECK(none.texelWorldSize == 0.0f);
    CHECK(none.viewProjection[0].x == 1.0f);
    CHECK(fitCascade(sphereAt({0.0f, 0.0f, 0.0f}, 1.0f), Bounds{}, {0.0f, 0.0f, 0.0f}, 1024).texelWorldSize == 0.0f);
    CHECK(fitCascade(sphereAt({0.0f, 0.0f, 0.0f}, 1.0f), Bounds{}, {0.0f, -1.0f, 0.0f}, 0).texelWorldSize == 0.0f);
}

TEST_CASE("the splits of the view grow from the near plane to the farthest distance, and the last is exactly there")
{
    for (const uint32_t count : {1u, 2u, 3u, 4u}) {
        const std::array<float, maxShadowCascades> splits = cascadeSplits(0.1f, 100.0f, count);
        float before = 0.1f;
        for (uint32_t i = 0; i < count; ++i) {
            CHECK(splits[i] > before);
            before = splits[i];
        }
        CHECK(splits[count - 1] == doctest::Approx(100.0f));
    }
    // With a mix of both ways, the first slice is much shorter than an even cut would make it, and the splits grow.
    const std::array<float, maxShadowCascades> four = cascadeSplits(0.1f, 100.0f, 4);
    CHECK(four[0] < 25.0f * 0.5f);
    CHECK(four[1] - four[0] < four[3] - four[2]); // each slice is deeper than the one before
    // A near plane beyond the far distance, or at zero, still makes splits that are numbers and not decreasing.
    const std::array<float, maxShadowCascades> odd = cascadeSplits(0.0f, 0.0f, 3);
    for (uint32_t i = 0; i < 3; ++i) CHECK(std::isfinite(odd[i]));
    CHECK(cascadeSplits(10.0f, 5.0f, 2)[1] >= 10.0f);
}

TEST_CASE("the sphere of a slice holds all eight corners of it, wherever the camera is and looks")
{
    const Vec3 positions[] = {{0.0f, 0.0f, 0.0f}, {10.0f, 5.0f, -3.0f}, {-40.0f, 20.0f, 60.0f}};
    const Vec3 targets[] = {{0.0f, 0.0f, -100.0f}, {50.0f, 0.0f, 0.0f}, {0.0f, -30.0f, 5.0f}};
    for (const Vec3& position : positions) {
        for (const Vec3& target : targets) {
            const ShadowCamera camera = cameraAt(position, target);
            const Mat4 world = camera.view.inverse();
            const Vec3 eye = world[3].xyz();
            const Vec3 right = world[0].xyz();
            const Vec3 up = world[1].xyz();
            const Vec3 forward = -world[2].xyz();
            for (const std::pair<float, float> range : {std::pair{0.1f, 5.0f}, std::pair{5.0f, 25.0f}, std::pair{25.0f, 100.0f}, std::pair{0.1f, 100.0f}, std::pair{50.0f, 50.5f}}) {
                const SliceSphere sphere = sliceSphere(camera, range.first, range.second);
                for (const float depth : {range.first, range.second}) {
                    for (const float sx : {-1.0f, 1.0f}) {
                        for (const float sy : {-1.0f, 1.0f}) {
                            const Vec3 corner = eye + forward * depth + right * (sx * depth * camera.tanHalfFovY * camera.aspect) + up * (sy * depth * camera.tanHalfFovY);
                            CHECK(length(corner - sphere.center) <= sphere.radius * 1.0005f);
                        }
                    }
                }
            }
        }
    }
}

TEST_CASE("the sphere of a slice is as small as it can be on the axis, and does not change when the camera turns around its place")
{
    const ShadowCamera ahead = cameraAt({0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -100.0f});
    const ShadowCamera aside = cameraAt({0.0f, 0.0f, 0.0f}, {100.0f, 20.0f, 0.0f});
    const SliceSphere a = sliceSphere(ahead, 5.0f, 40.0f);
    const SliceSphere b = sliceSphere(aside, 5.0f, 40.0f);
    CHECK(a.radius == doctest::Approx(b.radius).epsilon(1e-5)); // the radius is the same whichever way the camera looks: the map keeps its pixel size
    CHECK(length(a.center) == doctest::Approx(length(b.center)).epsilon(1e-4));
    // Shallow slices: the sphere is the far rectangle's, centred on it.
    const SliceSphere flat = sliceSphere(ahead, 50.0f, 50.1f);
    CHECK(flat.center.z == doctest::Approx(-50.1f).epsilon(1e-3));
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

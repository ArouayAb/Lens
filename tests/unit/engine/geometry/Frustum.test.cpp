// Tests of Frustum: whether a box can be seen by a camera, decided from its six planes. A test that decides what is not drawn must never say no to something that is seen.
#include <doctest/doctest.h>

#include <cmath>
#include <limits>
#include "engine/frame/CameraMath.hpp"
#include "engine/geometry/Frustum.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    // A camera at the origin looking down -Z (the default), 90 degrees up and down, as wide as it is high, from 1 to 100 away.
    Camera straightAhead()
    {
        Camera camera;
        camera.position = {0, 0, 0};
        camera.target = {0, 0, -1};
        camera.fovY = Angle::degrees(90.0f);
        camera.nearPlane = 1.0f;
        camera.farPlane = 100.0f;
        return camera;
    }

    Frustum frustumOf(const Camera& camera, float aspect = 1.0f)
    {
        return Frustum(camera.projection(aspect) * camera.view());
    }

    Bounds box(const Vec3& center, float half)
    {
        Bounds b;
        b.min = center - Vec3{half};
        b.max = center + Vec3{half};
        return b;
    }

} // namespace

TEST_CASE("a box in front of the camera, between the near and the far plane, can be seen")
{
    const Frustum frustum = frustumOf(straightAhead());
    CHECK(frustum.intersects(box({0, 0, -10}, 1.0f)));
    CHECK(frustum.intersects(box({0, 0, -50}, 5.0f)));
    CHECK(frustum.intersects(box({3, 2, -10}, 0.5f)));
}

TEST_CASE("a box behind the camera cannot be seen, and nor can one beyond the far plane or in front of the near one")
{
    const Frustum frustum = frustumOf(straightAhead());
    CHECK_FALSE(frustum.intersects(box({0, 0, 10}, 1.0f)));      // behind
    CHECK_FALSE(frustum.intersects(box({0, 0, -200}, 5.0f)));    // beyond the far plane
    CHECK_FALSE(frustum.intersects(box({0, 0, -0.2f}, 0.1f)));   // between the camera and the near plane
}

TEST_CASE("a box to the side, above or below the view cannot be seen, and one that is just inside can")
{
    const Frustum frustum = frustumOf(straightAhead()); // 90 degrees: at 10 away the view reaches 10 to each side
    CHECK_FALSE(frustum.intersects(box({20, 0, -10}, 1.0f)));
    CHECK_FALSE(frustum.intersects(box({-20, 0, -10}, 1.0f)));
    CHECK_FALSE(frustum.intersects(box({0, 20, -10}, 1.0f)));
    CHECK_FALSE(frustum.intersects(box({0, -20, -10}, 1.0f)));
    CHECK(frustum.intersects(box({9, 0, -10}, 1.0f)));            // reaches in from 8 to 10
    CHECK(frustum.intersects(box({-9, 0, -10}, 1.0f)));
    CHECK(frustum.intersects(box({0, 9, -10}, 1.0f)));
    CHECK(frustum.intersects(box({0, -9, -10}, 1.0f)));
}

TEST_CASE("a box that is big enough to hold the whole camera, or that crosses the view, can be seen though its middle is not in it")
{
    const Frustum frustum = frustumOf(straightAhead());
    CHECK(frustum.intersects(box({0, 0, 0}, 5.0f)));         // the camera is inside it
    CHECK(frustum.intersects(box({30, 0, -10}, 25.0f)));     // its middle is far to the side, an edge reaches into the view
    CHECK(frustum.intersects(box({0, 0, -50}, 1000.0f)));    // everything is inside it
}

TEST_CASE("the shape of the window matters: a wider window sees more to the sides")
{
    const Camera camera = straightAhead();
    CHECK_FALSE(frustumOf(camera, 1.0f).intersects(box({15, 0, -10}, 1.0f)));
    CHECK(frustumOf(camera, 2.0f).intersects(box({15, 0, -10}, 1.0f))); // twice as wide: 20 to each side at 10 away
}

TEST_CASE("the camera can be anywhere and turned any way: the same view is seen from its own place")
{
    Camera camera = straightAhead();
    camera.position = {100, 50, 20};
    camera.target = camera.position + Vec3{1, 0, 0}; // looking along +X
    const Frustum frustum = frustumOf(camera);
    CHECK(frustum.intersects(box(camera.position + Vec3{10, 0, 0}, 1.0f)));
    CHECK_FALSE(frustum.intersects(box(camera.position + Vec3{-10, 0, 0}, 1.0f)));
    CHECK_FALSE(frustum.intersects(box(camera.position + Vec3{0, 0, -10}, 1.0f))); // to the side of where it looks (and beyond the 90 degrees)
    CHECK_FALSE(frustum.intersects(box(camera.position + Vec3{200, 0, 0}, 1.0f))); // too far
}

TEST_CASE("it never says no to a box that has a point in the view: random boxes and the points of their insides")
{
    // The property that matters: whatever the camera and the box, if any point of the box is inside the view, the answer is yes. Points are projected by the matrix itself.
    uint32_t state = 99u;
    const auto random = [&state](float low, float high) {
        state = state * 1664525u + 1013904223u;
        return low + (high - low) * static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
    };
    int inside = 0, outside = 0;
    for (int trial = 0; trial < 3000; ++trial) {
        Camera camera;
        camera.position = {random(-50, 50), random(-50, 50), random(-50, 50)};
        camera.target = camera.position + normalize(Vec3{random(-1, 1), random(-1, 1), random(-1, 1)} + Vec3{0.0f, 0.001f, 0.0f});
        camera.fovY = Angle::degrees(random(20, 120));
        camera.nearPlane = random(0.1f, 2.0f);
        camera.farPlane = random(20.0f, 200.0f);
        const float aspect = random(0.5f, 2.5f);
        const Mat4 worldToClip = camera.projection(aspect) * camera.view();
        const Frustum frustum(worldToClip);

        Bounds b;
        const Vec3 center{random(-100, 100), random(-100, 100), random(-100, 100)};
        const Vec3 half{random(0.1f, 20), random(0.1f, 20), random(0.1f, 20)};
        b.min = center - half;
        b.max = center + half;

        bool aPointIsInside = false;
        for (int i = 0; i < 60 && !aPointIsInside; ++i) {
            const Vec3 p{random(b.min.x, b.max.x), random(b.min.y, b.max.y), random(b.min.z, b.max.z)};
            const Vec4 clip = worldToClip * Vec4{p.x, p.y, p.z, 1.0f};
            aPointIsInside = clip.w > 0.0f && std::fabs(clip.x) <= clip.w && std::fabs(clip.y) <= clip.w && clip.z >= 0.0f && clip.z <= clip.w;
        }
        if (aPointIsInside) {
            CHECK(frustum.intersects(b)); // a box with a visible point is never culled
            ++inside;
        } else {
            ++outside;
        }
    }
    CHECK(inside > 100);   // the trials really did have boxes that were seen,
    CHECK(outside > 100);  // and boxes that were not
}

TEST_CASE("a box that is far outside is culled: most random boxes that have no point in the view are said to be outside")
{
    // Conservative means a few boxes near the corners are kept for nothing; it must not be most of them.
    uint32_t state = 7u;
    const auto random = [&state](float low, float high) {
        state = state * 1664525u + 1013904223u;
        return low + (high - low) * static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
    };
    const Frustum frustum = frustumOf(straightAhead());
    int kept = 0;
    constexpr int total = 1000;
    for (int i = 0; i < total; ++i) {
        const Vec3 center{random(-300, 300), random(-300, 300), random(100.0f, 300.0f)}; // all behind the camera
        kept += frustum.intersects(box(center, random(0.5f, 5.0f))) ? 1 : 0;
    }
    CHECK(kept == 0);
}

TEST_CASE("a box with a number that is not a number is kept, so that it is drawn as it was before the test existed")
{
    const Frustum frustum = frustumOf(straightAhead());
    Bounds broken = box({0, 0, 10}, 1.0f); // behind the camera, but
    broken.min.x = std::numeric_limits<float>::quiet_NaN();
    broken.max.x = std::numeric_limits<float>::quiet_NaN();
    CHECK(frustum.intersects(broken));
}

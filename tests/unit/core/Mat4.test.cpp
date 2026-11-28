// Tests of the Mat4 type of lens/core (header only).
#include <doctest/doctest.h>

#include "data/MathSupport.hpp"
#include <lens/core/Mat4.hpp>

using namespace Lens;
using namespace LensTest;

TEST_CASE("Mat4 identity, translation, scaling and the order of combination")
{
    CHECK(Mat4::identity().transformPoint({1, 2, 3}) == Vec3{1, 2, 3});

    const Mat4 move = Mat4::translation({10, 0, 0});
    CHECK(move.transformPoint({1, 2, 3}) == Vec3{11, 2, 3});
    CHECK(move.transformDirection({1, 2, 3}) == Vec3{1, 2, 3});       // directions ignore translation
    CHECK(Mat4::scaling({2, 3, 4}).transformPoint({1, 1, 1}) == Vec3{2, 3, 4});

    // In a * b, b is applied first: scale, then rotate, then move.
    const Mat4 model = Mat4::translation({5, 0, 0}) * Mat4::rotation(Quat::angleAxis(Angle::degrees(90), Vec3::unitZ())) *
                       Mat4::scaling(Vec3{2.0f});
    CHECK(approxEqual(model.transformPoint({1, 0, 0}), Vec3{5, 2, 0}));  // (1,0,0) -> scaled (2,0,0) -> turned (0,2,0) -> moved (5,2,0)
}

TEST_CASE("Mat4 is stored column-major, ready for the GPU")
{
    const Mat4 m = Mat4::translation({7, 8, 9});
    const float* d = m.data();
    CHECK(d[12] == 7.0f); // the translation is in the last column
    CHECK(d[13] == 8.0f);
    CHECK(d[14] == 9.0f);
    CHECK(d[15] == 1.0f);
    CHECK(d[0] == 1.0f);

    float values[16];
    for (int i = 0; i < 16; ++i) values[i] = static_cast<float>(i);
    const Mat4 fromArray = Mat4::fromArray(values);
    CHECK(fromArray[1][2] == 6.0f); // [column][row]: element 1*4 + 2
    CHECK(fromArray.transposed()[2][1] == 6.0f);
    CHECK(fromArray.transposed().transposed() == fromArray);
}

TEST_CASE("Mat4 inverse and determinant")
{
    Random random;
    for (int i = 0; i < 30; ++i) {
        const Mat4 m = Mat4::translation(random.vec3()) * Mat4::rotation(random.quat()) * Mat4::scaling(random.vec3(2.0f) + Vec3{3.0f});
        CHECK(approxEqual(m * m.inverse(), Mat4::identity(), 1e-4f));
        CHECK(approxEqual(m.inverse() * m, Mat4::identity(), 1e-4f));
    }
    CHECK(Mat4::identity().determinant() == doctest::Approx(1.0f));
    CHECK(Mat4::scaling({2, 3, 4}).determinant() == doctest::Approx(24.0f));
    CHECK(Mat4::rotation(Quat::angleAxis(Angle::degrees(33), Vec3{1, 2, 3})).determinant() == doctest::Approx(1.0f));
}

TEST_CASE("rotation matrices and quaternions agree, and a matrix gives its quaternion back")
{
    Random random;
    for (int i = 0; i < 100; ++i) {
        const Quat q = random.quat();
        const Vec3 v = random.vec3();
        const Mat4 m = Mat4::rotation(q);
        CHECK(approxEqual(m.transformDirection(v), q * v, 1e-4f));
        CHECK(length(q * v) == doctest::Approx(length(v)).epsilon(0.0001)); // rotations keep lengths
        CHECK(approxEqual(m.toQuat(), q, 1e-4f));
    }
}

TEST_CASE("lookAt puts the eye at the origin and the target on the -Z axis")
{
    const Vec3 eye{3, 2, 5};
    const Vec3 target{-1, 1, 0};
    const Mat4 view = Mat4::lookAt(eye, target, Vec3::unitY());

    CHECK(approxEqual(view.transformPoint(eye), Vec3{0, 0, 0}, 1e-5f));
    const Vec3 seen = view.transformPoint(target);
    CHECK(seen.x == doctest::Approx(0.0f).epsilon(0.0001));
    CHECK(seen.y == doctest::Approx(0.0f).epsilon(0.0001));
    CHECK(seen.z == doctest::Approx(-distance(eye, target)));        // straight ahead, at the right distance
}

TEST_CASE("perspective maps the near plane to depth 0 and the far plane to depth 1")
{
    const Mat4 projection = Mat4::perspective(Angle::degrees(60), 16.0f / 9.0f, 0.1f, 100.0f);

    const auto depthOf = [&](float z) {
        const Vec4 clip = projection * Vec4{0, 0, z, 1};
        return clip.z / clip.w; // divide by w, as the GPU does
    };
    CHECK(depthOf(-0.1f) == doctest::Approx(0.0f).epsilon(0.001));
    CHECK(depthOf(-100.0f) == doctest::Approx(1.0f));
    CHECK(depthOf(-50.0f) > 0.9f);   // depth is not linear: most of the range is used up close

    // The edge of the view at distance d is d * tan(fov / 2) above the centre line: that maps to y = 1.
    const float d = 10.0f;
    const Vec4 top = projection * Vec4{0, d * std::tan(Angle::degrees(30).radians()), -d, 1};
    CHECK(top.y / top.w == doctest::Approx(1.0f));
    // The aspect ratio squeezes x: the same offset in x lands at 1 / aspect of where it would in y.
    const Vec4 side = projection * Vec4{d * std::tan(Angle::degrees(30).radians()), 0, -d, 1};
    CHECK(side.x / side.w == doctest::Approx(9.0f / 16.0f));
}

TEST_CASE("orthographic maps its box to the unit range")
{
    const Mat4 ortho = Mat4::orthographic(0, 800, 0, 600, 0.0f, 10.0f);
    const auto project = [&](Vec3 p) {
        const Vec4 clip = ortho * Vec4{p, 1};
        return Vec3{clip.x / clip.w, clip.y / clip.w, clip.z / clip.w};
    };
    CHECK(approxEqual(project({0, 0, 0}), Vec3{-1, -1, 0}));
    CHECK(approxEqual(project({800, 600, -10}), Vec3{1, 1, 1}));
    CHECK(approxEqual(project({400, 300, -5}), Vec3{0, 0, 0.5f}));
}

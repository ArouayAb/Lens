// Tests for the math types in lens/core. GLM is used here only as a reference: wherever possible our results are
// compared with the ones of a well-tested library.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#define GLM_FORCE_DEPTH_ZERO_TO_ONE // Vulkan-style depth range, like our projection matrices
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <lens/core/Math.hpp>

using namespace Lens;

// --- helpers --------------------------------------------------------------------------------------

namespace {

    // A tiny deterministic random number generator, so the tests are reproducible.
    struct Random {
        uint32_t state{12345};
        float next() // 0..1
        {
            state = state * 1664525u + 1013904223u;
            return static_cast<float>(state >> 8) / static_cast<float>(1u << 24);
        }
        float range(float low, float high) { return low + (high - low) * next(); }
        Vec3 vec3(float limit = 5.0f) { return {range(-limit, limit), range(-limit, limit), range(-limit, limit)}; }
        Vec3 unitVec3() { return normalize(vec3(1.0f) + Vec3{0.01f, 0.0f, 0.0f}); }
        Quat quat() { return Quat::angleAxis(Angle::radians(range(-3.1f, 3.1f)), unitVec3()); }
    };

    glm::vec3 toGlm(const Vec3& v) { return {v.x, v.y, v.z}; }
    glm::quat toGlm(const Quat& q) { return {q.w, q.x, q.y, q.z}; }
    glm::mat4 toGlm(const Mat4& m)
    {
        glm::mat4 result;
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r) result[c][r] = m[static_cast<size_t>(c)][static_cast<size_t>(r)];
        return result;
    }

    bool same(const glm::mat4& expected, const Mat4& actual, float tolerance = 1e-5f)
    {
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r)
                if (!approxEqual(expected[c][r], actual[static_cast<size_t>(c)][static_cast<size_t>(r)], tolerance)) return false;
        return true;
    }

    bool same(const glm::vec3& expected, const Vec3& actual, float tolerance = 1e-5f)
    {
        return approxEqual(expected.x, actual.x, tolerance) && approxEqual(expected.y, actual.y, tolerance) && approxEqual(expected.z, actual.z, tolerance);
    }

    bool same(const glm::quat& expected, const Quat& actual, float tolerance = 1e-5f)
    {
        return approxEqual(Quat{expected.w, expected.x, expected.y, expected.z}, actual, tolerance);
    }

} // namespace

// --- Vec2 -----------------------------------------------------------------------------------------

TEST_CASE("Vec2 arithmetic works component by component")
{
    const Vec2 a{3.0f, 4.0f};
    const Vec2 b{1.0f, 2.0f};

    CHECK(a + b == Vec2{4.0f, 6.0f});
    CHECK(a - b == Vec2{2.0f, 2.0f});
    CHECK(a * b == Vec2{3.0f, 8.0f});    // component-wise, not a dot product
    CHECK(a / b == Vec2{3.0f, 2.0f});
    CHECK(a * 2.0f == Vec2{6.0f, 8.0f});
    CHECK(2.0f * a == Vec2{6.0f, 8.0f});
    CHECK(a / 2.0f == Vec2{1.5f, 2.0f});
    CHECK(-a == Vec2{-3.0f, -4.0f});

    Vec2 c = a;
    c += b;
    c -= Vec2{1.0f, 1.0f};
    c *= 2.0f;
    CHECK(c == Vec2{6.0f, 10.0f});
}

TEST_CASE("Vec2 geometry helpers")
{
    CHECK(dot(Vec2{1, 2}, Vec2{3, 4}) == 11.0f);
    CHECK(cross(Vec2{1, 0}, Vec2{0, 1}) == 1.0f);            // counter-clockwise: positive
    CHECK(cross(Vec2{0, 1}, Vec2{1, 0}) == -1.0f);
    CHECK(length(Vec2{3, 4}) == doctest::Approx(5.0f));
    CHECK(lengthSquared(Vec2{3, 4}) == 25.0f);
    CHECK(distance(Vec2{1, 1}, Vec2{4, 5}) == doctest::Approx(5.0f));
    CHECK(length(normalize(Vec2{10, 0})) == doctest::Approx(1.0f));
    CHECK(normalize(Vec2{10, 0}) == Vec2{1, 0});
    CHECK(normalize(Vec2{0, 0}) == Vec2{0, 0});              // no direction: stays zero, no NaN
    CHECK(perpendicular(Vec2{1, 0}) == Vec2{0, 1});
    CHECK(min(Vec2{1, 5}, Vec2{3, 2}) == Vec2{1, 2});
    CHECK(max(Vec2{1, 5}, Vec2{3, 2}) == Vec2{3, 5});
    CHECK(clamp(Vec2{-1, 9}, Vec2{0, 0}, Vec2{5, 5}) == Vec2{0, 5});
    CHECK(lerp(Vec2{0, 0}, Vec2{10, 20}, 0.25f) == Vec2{2.5f, 5.0f});
}

TEST_CASE("Vec2 can be used at compile time, indexed and converted")
{
    constexpr Vec2 a{1.0f, 2.0f};
    constexpr Vec2 b = a * 2.0f + Vec2::unitX();
    static_assert(b.x == 3.0f && b.y == 4.0f);

    Vec2 v{7, 8};
    CHECK(v[0] == 7.0f);
    CHECK(v[1] == 8.0f);
    v[1] = 9.0f;
    CHECK(v.y == 9.0f);

    const Vec2i pixel{640, 360};
    const Vec2 asFloat{pixel};
    CHECK(asFloat == Vec2{640.0f, 360.0f});
    CHECK(Vec2i{7, 3} / 2 == Vec2i{3, 1});                    // integer division, as in C++
    CHECK(Vec2{5.0f} == Vec2{5.0f, 5.0f});

    const Point p{1, 2}; // Point is just Vec2
    static_assert(std::is_same_v<Point, Vec2>);
    CHECK(p == Vec2{1, 2});
}

// --- Vec3, Vec4 -----------------------------------------------------------------------------------

TEST_CASE("Vec3 cross product is right-handed and helpers behave")
{
    CHECK(cross(Vec3::unitX(), Vec3::unitY()) == Vec3::unitZ());
    CHECK(cross(Vec3::unitY(), Vec3::unitZ()) == Vec3::unitX());
    CHECK(cross(Vec3::unitY(), Vec3::unitX()) == -Vec3::unitZ());
    CHECK(dot(Vec3{1, 2, 3}, Vec3{4, 5, 6}) == 32.0f);
    CHECK(length(Vec3{2, 3, 6}) == doctest::Approx(7.0f));
    CHECK(distance(Vec3{1, 1, 1}, Vec3{1, 1, 4}) == doctest::Approx(3.0f));
    CHECK(normalize(Vec3{0, 0, 0}) == Vec3{});
    CHECK(Vec3{1, 2, 3} * Vec3{2, 2, 2} == Vec3{2, 4, 6});
    CHECK(Vec3{1, 2, 3}.xy() == Vec2{1, 2});
    CHECK(Vec3{Vec2{1, 2}, 3.0f} == Vec3{1, 2, 3});
    CHECK(reflect(Vec3{1, -1, 0}, Vec3::unitY()) == Vec3{1, 1, 0}); // bounces off a floor
    CHECK(approxEqual(Vec3{1, 2, 3}, Vec3{1, 2, 3.000001f}));
}

TEST_CASE("Vec4 basics")
{
    const Vec4 v{1, 2, 3, 4};
    CHECK(v.xyz() == Vec3{1, 2, 3});
    CHECK(dot(v, v) == 30.0f);
    CHECK(v * 2.0f == Vec4{2, 4, 6, 8});
    CHECK(v + v == Vec4{2, 4, 6, 8});
    CHECK(Vec4{Vec3{1, 2, 3}, 1.0f} == Vec4{1, 2, 3, 1});
    CHECK(v[3] == 4.0f);
}

TEST_CASE("the layout of the vector types is what the GPU expects")
{
    static_assert(sizeof(Vec2) == 2 * sizeof(float));
    static_assert(sizeof(Vec3) == 3 * sizeof(float));
    static_assert(sizeof(Vec4) == 4 * sizeof(float));
    static_assert(sizeof(Quat) == 4 * sizeof(float));
    static_assert(sizeof(Mat4) == 16 * sizeof(float));
    static_assert(std::is_trivially_copyable_v<Vec3> && std::is_standard_layout_v<Vec3>);
    static_assert(std::is_trivially_copyable_v<Mat4> && std::is_standard_layout_v<Mat4>);
}

// --- Angle ----------------------------------------------------------------------------------------

TEST_CASE("an angle converts between degrees and radians")
{
    CHECK(Angle::degrees(180).radians() == doctest::Approx(pi));
    CHECK(Angle::radians(pi / 2).degrees() == doctest::Approx(90.0f));
    CHECK(Angle::degrees(90) + Angle::degrees(45) == Angle::degrees(135));
    CHECK((Angle::degrees(90) * 2.0f).degrees() == doctest::Approx(180.0f));
    CHECK((-Angle::degrees(30)).degrees() == doctest::Approx(-30.0f));
    CHECK(Angle::degrees(90) / Angle::degrees(45) == doctest::Approx(2.0f));
    CHECK(Angle::degrees(10) < Angle::degrees(20));
    CHECK(sin(Angle::degrees(90)) == doctest::Approx(1.0f));
    CHECK(cos(Angle::degrees(60)) == doctest::Approx(0.5f));
    CHECK(Angle{}.radians() == 0.0f);
    static_assert(Angle::degrees(180).radians() > 3.14f);
}

// --- Rect and Size --------------------------------------------------------------------------------

TEST_CASE("Size")
{
    CHECK(Size{4, 2}.area() == 8.0f);
    CHECK(Size{4, 2}.aspectRatio() == 2.0f);
    CHECK(Size{0, 5}.isEmpty());
    CHECK_FALSE(Size{1, 1}.isEmpty());
    CHECK(SizeI{1920, 1080}.toVec2() == Vec2i{1920, 1080});
}

TEST_CASE("Rect edges and corners")
{
    const Rect r{10, 20, 30, 40};
    CHECK(r.minX() == 10.0f);
    CHECK(r.maxX() == 40.0f);
    CHECK(r.minY() == 20.0f);
    CHECK(r.maxY() == 60.0f);
    CHECK(r.min() == Vec2{10, 20});
    CHECK(r.max() == Vec2{40, 60});
    CHECK(r.center() == Vec2{25, 40});
    CHECK(Rect::fromCorners({1, 2}, {4, 8}) == Rect{1, 2, 3, 6});
    CHECK(RectI{0, 0, 5, 5}.center() == Vec2i{2, 2});
}

TEST_CASE("Rect is half-open: the minimum edge is inside, the maximum edge is outside")
{
    const RectI r{0, 0, 10, 10}; // exactly the pixels 0..9
    CHECK(r.contains(Vec2i{0, 0}));
    CHECK(r.contains(Vec2i{9, 9}));
    CHECK_FALSE(r.contains(Vec2i{10, 5}));
    CHECK_FALSE(r.contains(Vec2i{5, 10}));
    CHECK_FALSE(r.contains(Vec2i{-1, 5}));

    CHECK(r.contains(RectI{2, 2, 3, 3}));
    CHECK(r.contains(r));
    CHECK_FALSE(r.contains(RectI{5, 5, 6, 6}));       // sticks out
    CHECK_FALSE(r.contains(RectI{2, 2, 0, 3}));       // an empty rectangle is not "inside"
}

TEST_CASE("Rect intersection and union")
{
    const Rect a{0, 0, 10, 10};
    const Rect b{5, 5, 10, 10};
    CHECK(a.intersects(b));
    CHECK(a.intersection(b) == Rect{5, 5, 5, 5});
    CHECK(a.united(b) == Rect{0, 0, 15, 15});

    const Rect touching{10, 0, 5, 5}; // shares only the edge x = 10
    CHECK_FALSE(a.intersects(touching));
    CHECK(a.intersection(touching).isEmpty());

    const Rect apart{50, 50, 1, 1};
    CHECK_FALSE(a.intersects(apart));
    CHECK(a.intersection(apart) == Rect{});

    const Rect empty{3, 3, 0, 0};
    CHECK_FALSE(a.intersects(empty));
    CHECK(a.united(empty) == a);                       // an empty rectangle adds nothing
    CHECK(empty.united(a) == a);

    CHECK(a.expandedBy(2) == Rect{-2, -2, 14, 14});
    CHECK(a.expandedBy(-2) == Rect{2, 2, 6, 6});
    CHECK(a.translated({3, 4}) == Rect{3, 4, 10, 10});
}

// --- Color ----------------------------------------------------------------------------------------

TEST_CASE("Color construction and conversion")
{
    CHECK(Color::fromBytes(255, 128, 0) == Color{1.0f, 128.0f / 255.0f, 0.0f, 1.0f});
    CHECK(Color::fromHex(0xFF0000) == Color::red());
    CHECK(Color::fromHex(0x00FF00, 0.5f) == Color{0, 1, 0, 0.5f});
    CHECK(Color::red().withAlpha(0.25f).a == 0.25f);

    const auto bytes = Color{1.0f, 0.5f, 0.0f, 1.0f}.toBytes();
    CHECK(bytes[0] == 255);
    CHECK(bytes[1] == 128); // 127.5 rounds up
    CHECK(bytes[2] == 0);
    CHECK(bytes[3] == 255);
    CHECK(Color{2.0f, -1.0f, 0.0f}.toBytes()[0] == 255);   // out of range is clamped
    CHECK(Color{2.0f, -1.0f, 0.0f}.toBytes()[1] == 0);

    CHECK(Color::red() + Color::green() == Color{1, 1, 0, 2});
    CHECK(Color::white() * 0.5f == Color{0.5f, 0.5f, 0.5f, 0.5f});
    CHECK(Color::red() * Color{0.5f, 1, 1, 1} == Color{0.5f, 0, 0, 1});
    CHECK(lerp(Color::black(), Color::white(), 0.5f) == Color{0.5f, 0.5f, 0.5f, 1.0f});
}

TEST_CASE("sRGB and linear conversions are inverses and match known values")
{
    CHECK(Color::linearToSrgb(0.0f) == 0.0f);
    CHECK(Color::linearToSrgb(1.0f) == doctest::Approx(1.0f));
    CHECK(Color::linearToSrgb(0.5f) == doctest::Approx(0.735357f)); // half the light looks about 74 percent bright
    CHECK(Color::srgbToLinear(0.735357f) == doctest::Approx(0.5f).epsilon(0.0001));

    for (float v : {0.0f, 0.001f, 0.2f, 0.5f, 0.9f, 1.0f}) {
        CHECK(Color::srgbToLinear(Color::linearToSrgb(v)) == doctest::Approx(v).epsilon(0.0001));
    }
    const Color srgb = Color{0.2f, 0.4f, 0.6f, 0.3f}.toLinear().toSrgb();
    CHECK(srgb.r == doctest::Approx(0.2f));
    CHECK(srgb.a == 0.3f); // alpha is never converted
}

// --- Quat -----------------------------------------------------------------------------------------

TEST_CASE("a quaternion rotates vectors")
{
    const Quat quarterAroundZ = Quat::angleAxis(Angle::degrees(90), Vec3::unitZ());
    CHECK(approxEqual(quarterAroundZ * Vec3::unitX(), Vec3::unitY())); // X turns into Y, counter-clockwise
    CHECK(approxEqual(quarterAroundZ * Vec3::unitY(), -Vec3::unitX()));
    CHECK(approxEqual(quarterAroundZ * Vec3::unitZ(), Vec3::unitZ())); // the axis itself does not move

    const Quat quarterAroundY = Quat::angleAxis(Angle::degrees(90), Vec3::unitY());
    CHECK(approxEqual(quarterAroundY * Vec3{0, 0, -1}, Vec3{-1, 0, 0})); // a camera turns to the left

    CHECK(Quat::identity() * Vec3{1, 2, 3} == Vec3{1, 2, 3});
    CHECK(approxEqual(Quat::angleAxis(Angle::degrees(90), Vec3{0, 0, 5}), quarterAroundZ)); // the axis is normalized
}

TEST_CASE("multiplying quaternions combines rotations, right one first")
{
    const Quat aroundZ = Quat::angleAxis(Angle::degrees(90), Vec3::unitZ());
    const Quat aroundX = Quat::angleAxis(Angle::degrees(90), Vec3::unitX());

    // First turn around X (Y -> Z), then around Z (Z stays): Y ends up at Z.
    CHECK(approxEqual((aroundZ * aroundX) * Vec3::unitY(), Vec3::unitZ()));
    // The other order: first around Z (Y -> -X), then around X (-X stays): Y ends up at -X.
    CHECK(approxEqual((aroundX * aroundZ) * Vec3::unitY(), -Vec3::unitX()));
}

TEST_CASE("quaternion inverse, conjugate, length and normalization")
{
    Random random;
    for (int i = 0; i < 50; ++i) {
        const Quat q = random.quat();
        CHECK(q.length() == doctest::Approx(1.0f).epsilon(0.0001));
        CHECK(approxEqual(q * q.inverse(), Quat::identity()));
        CHECK(approxEqual(q.conjugate(), q.inverse()));
    }
    CHECK(Quat{2, 0, 0, 0}.normalized() == Quat::identity());
    CHECK(Quat{0, 0, 0, 0}.normalized() == Quat::identity()); // no division by zero
}

TEST_CASE("slerp blends along the shortest arc")
{
    const Quat a = Quat::identity();
    const Quat b = Quat::angleAxis(Angle::degrees(90), Vec3::unitY());
    CHECK(approxEqual(slerp(a, b, 0.0f), a));
    CHECK(approxEqual(slerp(a, b, 1.0f), b));
    CHECK(approxEqual(slerp(a, b, 0.5f), Quat::angleAxis(Angle::degrees(45), Vec3::unitY())));

    // -b is the same rotation as b: slerp must still take the short way and end in the same place.
    const Quat negated{-b.w, -b.x, -b.y, -b.z};
    CHECK(approxEqual(slerp(a, negated, 0.5f), Quat::angleAxis(Angle::degrees(45), Vec3::unitY())));
    CHECK(approxEqual(slerp(a, a, 0.3f), a)); // equal inputs: no division by zero
}

TEST_CASE("lookRotation points -Z at the given direction")
{
    for (const Vec3 target : {Vec3{0, 0, -1}, Vec3{1, 0, 0}, Vec3{0, 0, 1}, Vec3{1, 2, 3}, Vec3{-3, -1, -2}}) {
        const Quat q = Quat::lookRotation(target);
        CHECK(approxEqual(q * Vec3{0, 0, -1}, normalize(target)));
        CHECK(approxEqual(q * Vec3::unitY(), q * Vec3::unitY())); // sanity: usable
        CHECK(q.length() == doctest::Approx(1.0f).epsilon(0.0001));
    }
    // Looking straight ahead keeps Y up.
    CHECK(approxEqual(Quat::lookRotation({0, 0, -1}) * Vec3::unitY(), Vec3::unitY()));
}

TEST_CASE("Euler angles: fromEuler applies X, then Y, then Z, and toEuler gives them back")
{
    const Angle x = Angle::degrees(20), y = Angle::degrees(30), z = Angle::degrees(40);
    const Quat combined = Quat::fromEuler(x, y, z);
    const Quat stepwise = Quat::angleAxis(z, Vec3::unitZ()) * Quat::angleAxis(y, Vec3::unitY()) * Quat::angleAxis(x, Vec3::unitX());
    CHECK(approxEqual(combined, stepwise));

    const EulerAngles back = combined.toEuler();
    CHECK(back.x.degrees() == doctest::Approx(20.0f).epsilon(0.001));
    CHECK(back.y.degrees() == doctest::Approx(30.0f).epsilon(0.001));
    CHECK(back.z.degrees() == doctest::Approx(40.0f).epsilon(0.001));
}

// --- Mat4 -----------------------------------------------------------------------------------------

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

// --- Cross-check against GLM ------------------------------------------------------------------------

TEST_CASE("our matrices match GLM's")
{
    Random random;
    for (int i = 0; i < 20; ++i) {
        const Vec3 offset = random.vec3();
        const Vec3 factors = random.vec3(2.0f) + Vec3{3.0f};
        const Quat q = random.quat();

        CHECK(same(glm::translate(glm::mat4(1.0f), toGlm(offset)), Mat4::translation(offset)));
        CHECK(same(glm::scale(glm::mat4(1.0f), toGlm(factors)), Mat4::scaling(factors)));
        CHECK(same(glm::mat4_cast(toGlm(q)), Mat4::rotation(q)));

        const Mat4 a = Mat4::translation(offset) * Mat4::rotation(q) * Mat4::scaling(factors);
        const Mat4 b = Mat4::rotation(random.quat()) * Mat4::translation(random.vec3());
        CHECK(same(toGlm(a) * toGlm(b), a * b, 1e-4f));
        CHECK(same(glm::inverse(toGlm(a)), a.inverse(), 1e-4f));
        CHECK(a.determinant() == doctest::Approx(glm::determinant(toGlm(a))).epsilon(0.0001));
        CHECK(same(glm::transpose(toGlm(a)), a.transposed()));

        const Vec3 p = random.vec3();
        const glm::vec4 expected = toGlm(a) * glm::vec4(toGlm(p), 1.0f);
        const Vec4 actual = a * Vec4{p, 1.0f};
        CHECK(approxEqual(expected.x, actual.x, 1e-4f));
        CHECK(approxEqual(expected.w, actual.w, 1e-4f));
    }
}

TEST_CASE("lookAt, perspective and orthographic match GLM's")
{
    Random random;
    for (int i = 0; i < 20; ++i) {
        const Vec3 eye = random.vec3();
        const Vec3 target = random.vec3();
        CHECK(same(glm::lookAt(toGlm(eye), toGlm(target), glm::vec3(0, 1, 0)), Mat4::lookAt(eye, target, Vec3::unitY()), 1e-4f));

        const float fov = random.range(20.0f, 120.0f);
        const float aspect = random.range(0.5f, 2.5f);
        const float nearPlane = random.range(0.05f, 1.0f);
        const float farPlane = random.range(50.0f, 500.0f);
        CHECK(same(glm::perspective(glm::radians(fov), aspect, nearPlane, farPlane),
                   Mat4::perspective(Angle::degrees(fov), aspect, nearPlane, farPlane), 1e-4f));
        CHECK(same(glm::orthoRH_ZO(0.0f, 800.0f, 0.0f, 600.0f, nearPlane, farPlane),
                   Mat4::orthographic(0.0f, 800.0f, 0.0f, 600.0f, nearPlane, farPlane), 1e-4f));
    }
}

TEST_CASE("our quaternions match GLM's")
{
    Random random;
    for (int i = 0; i < 50; ++i) {
        const Vec3 axis = random.unitVec3();
        const Angle angle = Angle::radians(random.range(-3.1f, 3.1f));
        const Quat ours = Quat::angleAxis(angle, axis);
        const glm::quat theirs = glm::angleAxis(angle.radians(), toGlm(axis));
        CHECK(same(theirs, ours));

        const Vec3 v = random.vec3();
        CHECK(same(theirs * toGlm(v), ours * v, 1e-4f));

        const Quat other = random.quat();
        CHECK(same(toGlm(ours) * toGlm(other), ours * other, 1e-4f));
        CHECK(same(glm::slerp(toGlm(ours), toGlm(other), 0.3f), slerp(ours, other, 0.3f), 1e-4f));

        const Angle ex = Angle::radians(random.range(-1.4f, 1.4f)), ey = Angle::radians(random.range(-1.4f, 1.4f)), ez = Angle::radians(random.range(-1.4f, 1.4f));
        const glm::quat fromEuler = glm::quat(glm::vec3(ex.radians(), ey.radians(), ez.radians()));
        CHECK(same(fromEuler, Quat::fromEuler(ex, ey, ez)));

        const glm::vec3 euler = glm::eulerAngles(fromEuler);
        const EulerAngles ours3 = Quat::fromEuler(ex, ey, ez).toEuler();
        CHECK(approxEqual(euler.x, ours3.x.radians(), 1e-4f));
        CHECK(approxEqual(euler.y, ours3.y.radians(), 1e-4f));
        CHECK(approxEqual(euler.z, ours3.z.radians(), 1e-4f));

        CHECK(same(glm::quat_cast(glm::mat4_cast(toGlm(ours))), ours, 1e-4f));
    }
}

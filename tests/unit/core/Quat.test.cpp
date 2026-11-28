// Tests of the Quat type of lens/core (header only).
#include <doctest/doctest.h>

#include "data/MathSupport.hpp"
#include <lens/core/Quat.hpp>

using namespace Lens;
using namespace LensTest;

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

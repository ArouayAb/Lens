// Tests of the GlmReference type of lens/core (header only).
#include <doctest/doctest.h>

#include "data/MathSupport.hpp"

using namespace Lens;
using namespace LensTest;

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

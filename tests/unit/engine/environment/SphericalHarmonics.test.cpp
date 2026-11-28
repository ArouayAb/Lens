// Tests of SphericalHarmonics: how much light a sky gives a surface, from nine numbers, checked against sums that can be worked out by hand.
#include <doctest/doctest.h>

#include <cmath>
#include "engine/environment/SphericalHarmonics.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    Vec3 constantSky(const Vec3&)
    {
        return {0.5f, 0.25f, 1.0f};
    }

} // namespace

TEST_CASE("a sky that is one colour everywhere gives every surface that colour, whichever way it faces")
{
    const ShCoefficients coefficients = projectSky(constantSky);
    for (const Vec3 normal : {Vec3{0, 1, 0}, Vec3{0, -1, 0}, Vec3{1, 0, 0}, normalize(Vec3{1, 1, 1}), normalize(Vec3{-3, 0.5f, 2})}) {
        const Vec3 light = irradianceOverPi(coefficients, normal);
        CHECK(light.x == doctest::Approx(0.5f).epsilon(0.01));
        CHECK(light.y == doctest::Approx(0.25f).epsilon(0.01));
        CHECK(light.z == doctest::Approx(1.0f).epsilon(0.01));
    }
}

TEST_CASE("the basis functions have the values they are known by")
{
    const std::array<float, 9> up = shBasis({0.0f, 1.0f, 0.0f});
    CHECK(up[0] == doctest::Approx(0.282095f));
    CHECK(up[1] == doctest::Approx(0.488603f)); // y
    CHECK(up[2] == 0.0f);                       // z
    CHECK(up[3] == 0.0f);                       // x
    CHECK(up[6] == doctest::Approx(-0.315392f)); // 3 z z - 1 = -1 at z = 0
    CHECK(up[8] == doctest::Approx(-0.546274f)); // x x - y y = -1

    // The squares of the functions add up to the same number in every direction (the sum of squares of the basis of a band does not depend on it).
    const std::array<float, 9> other = shBasis(normalize(Vec3{0.3f, -0.7f, 0.64f}));
    float sumUp = 0.0f;
    float sumOther = 0.0f;
    for (size_t i = 1; i < 4; ++i) {
        sumUp += up[i] * up[i];
        sumOther += other[i] * other[i];
    }
    CHECK(sumUp == doctest::Approx(sumOther));
}

TEST_CASE("a sky that is bright above and dark below lights surfaces that face up and leaves those that face down dark")
{
    const auto halfSky = [](const Vec3& direction) { return direction.y > 0.0f ? Vec3{1.0f, 1.0f, 1.0f} : Vec3{0.0f, 0.0f, 0.0f}; };
    const ShCoefficients coefficients = projectSky(halfSky);
    // A surface that faces straight up sees exactly the bright half: all the light there is, which is one (by the cosine weighting it collects pi, over pi).
    CHECK(irradianceOverPi(coefficients, {0, 1, 0}).x == doctest::Approx(1.0f).epsilon(0.1)); // order 2 is an approximation: a sharp edge rings a little
    CHECK(irradianceOverPi(coefficients, {0, -1, 0}).x == doctest::Approx(0.0f).epsilon(0.1));
    // Facing sideways, a surface sees half of the bright half: half the light.
    CHECK(irradianceOverPi(coefficients, {1, 0, 0}).x == doctest::Approx(0.5f).epsilon(0.05));
    CHECK(irradianceOverPi(coefficients, {0, 1, 0}).x > irradianceOverPi(coefficients, {1, 0, 0}).x);
    CHECK(irradianceOverPi(coefficients, {1, 0, 0}).x > irradianceOverPi(coefficients, {0, -1, 0}).x);
}

TEST_CASE("a sky with a bright side gives surfaces that face it more light than surfaces that face away")
{
    const auto sunSide = [](const Vec3& direction) { return Vec3{1.0f, 1.0f, 1.0f} * std::max(direction.x, 0.0f) * 4.0f; };
    const ShCoefficients coefficients = projectSky(sunSide);
    CHECK(irradianceOverPi(coefficients, {1, 0, 0}).x > irradianceOverPi(coefficients, {0, 0, 1}).x);
    CHECK(irradianceOverPi(coefficients, {0, 0, 1}).x > irradianceOverPi(coefficients, {-1, 0, 0}).x - 0.001f);
    CHECK(irradianceOverPi(coefficients, {-1, 0, 0}).x >= -0.05f); // order 2 may ring a little below zero, never by much
}

TEST_CASE("the grid is fine enough: doubling the number of rows changes the result very little")
{
    const auto sky = [](const Vec3& direction) { return Vec3{0.2f + 0.3f * direction.y, 0.4f, 0.5f - 0.2f * direction.x}; };
    const ShCoefficients coarse = projectSky(sky, 32);
    const ShCoefficients fine = projectSky(sky, 128);
    for (size_t i = 0; i < 9; ++i) {
        CHECK(coarse.terms[i].x == doctest::Approx(fine.terms[i].x).epsilon(0.02).scale(1.0));
    }
}

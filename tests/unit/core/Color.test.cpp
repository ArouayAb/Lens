// Tests of the Color type of lens/core (header only).
#include <doctest/doctest.h>

#include <lens/core/Math.hpp>
#include <lens/core/Color.hpp>

using namespace Lens;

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

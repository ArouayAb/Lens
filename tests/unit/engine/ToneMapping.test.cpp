// Tests of ToneMapping: the curves that turn HDR light into what a screen shows, with plain numbers.
#include <doctest/doctest.h>

#include <algorithm>
#include "engine/ToneMapping.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    constexpr ToneMapper allMappers[] = {ToneMapper::Aces, ToneMapper::Reinhard, ToneMapper::Neutral, ToneMapper::Linear};

} // namespace

TEST_CASE("an exposure of one stop doubles the light, and minus one halves it")
{
    CHECK(exposureFactor(0.0f) == 1.0f);
    CHECK(exposureFactor(1.0f) == 2.0f);
    CHECK(exposureFactor(-1.0f) == 0.5f);
    CHECK(exposureFactor(3.0f) == 8.0f);
}

TEST_CASE("the linear curve cuts at 1 and changes nothing below it")
{
    const Vec3 mapped = toneMap({0.25f, 1.0f, 7.0f}, ToneMapper::Linear);
    CHECK(mapped.x == 0.25f);
    CHECK(mapped.y == 1.0f);
    CHECK(mapped.z == 1.0f);
    CHECK(toneMap({-3.0f, 0.0f, 0.5f}, ToneMapper::Linear).x == 0.0f);
}

TEST_CASE("Reinhard maps 1 to a half and never reaches 1")
{
    CHECK(toneMap({1.0f, 1.0f, 1.0f}, ToneMapper::Reinhard).x == doctest::Approx(0.5f));
    CHECK(toneMap({3.0f, 0.0f, 1000.0f}, ToneMapper::Reinhard).x == doctest::Approx(0.75f));
    CHECK(toneMap({3.0f, 0.0f, 1000.0f}, ToneMapper::Reinhard).z < 1.0f);
    CHECK(toneMap({3.0f, 0.0f, 1000.0f}, ToneMapper::Reinhard).y == 0.0f);
}

TEST_CASE("ACES maps the numbers it is known by: middle grey, one, and very bright light")
{
    CHECK(toneMap({0.0f, 0.0f, 0.0f}, ToneMapper::Aces).x == doctest::Approx(0.0f).epsilon(1e-6));
    CHECK(toneMap({0.18f, 0.18f, 0.18f}, ToneMapper::Aces).x == doctest::Approx(0.2669f).epsilon(0.001)); // the fit's middle grey
    CHECK(toneMap({1.0f, 1.0f, 1.0f}, ToneMapper::Aces).x == doctest::Approx(0.8038f).epsilon(0.001));
    CHECK(toneMap({100.0f, 100.0f, 100.0f}, ToneMapper::Aces).x == 1.0f); // the shoulder reaches white
}

TEST_CASE("Neutral leaves ordinary colours almost as they are, and compresses only the brightest part")
{
    const Vec3 grey = toneMap({0.5f, 0.5f, 0.5f}, ToneMapper::Neutral);
    CHECK(grey.x == doctest::Approx(0.46f)); // a small offset at the bottom, nothing else below the compression
    CHECK(toneMap({0.0f, 0.0f, 0.0f}, ToneMapper::Neutral).x == 0.0f);
    CHECK(toneMap({0.04f, 0.04f, 0.04f}, ToneMapper::Neutral).x == doctest::Approx(0.01f)); // the darkest part is bent so it reaches 0

    const Vec3 bright = toneMap({10.0f, 10.0f, 10.0f}, ToneMapper::Neutral);
    CHECK(bright.x > 0.98f);
    CHECK(bright.x <= 1.0f);

    // The order of the channels survives (a saturated orange stays orange).
    const Vec3 orange = toneMap({4.0f, 1.0f, 0.2f}, ToneMapper::Neutral);
    CHECK(orange.x > orange.y);
    CHECK(orange.y > orange.z);
}

TEST_CASE("every curve gives numbers from 0 to 1, whatever it is given, and negative light is black")
{
    for (const ToneMapper mapper : allMappers) {
        for (const float value : {-5.0f, 0.0f, 0.001f, 0.18f, 1.0f, 5.0f, 100.0f, 65000.0f}) {
            const Vec3 mapped = toneMap({value, value * 0.5f, value * 2.0f}, mapper);
            for (const float channel : {mapped.x, mapped.y, mapped.z}) {
                CHECK(channel >= 0.0f);
                CHECK(channel <= 1.0f);
            }
        }
        CHECK(toneMap({-1.0f, -1.0f, -1.0f}, mapper).x == 0.0f);
    }
}

TEST_CASE("more light is never darker: every curve rises with its input")
{
    for (const ToneMapper mapper : allMappers) {
        float previous = -1.0f;
        for (float value = 0.0f; value <= 20.0f; value += 0.05f) {
            const float mapped = toneMap({value, value, value}, mapper).x;
            CHECK(mapped >= previous - 1e-6f);
            previous = mapped;
        }
    }
}

TEST_CASE("linear light becomes sRGB the way an sRGB image stores it")
{
    CHECK(linearToSrgb(0.0f) == 0.0f);
    CHECK(linearToSrgb(1.0f) == doctest::Approx(1.0f));
    CHECK(linearToSrgb(0.5f) == doctest::Approx(0.7354f).epsilon(0.001));
    CHECK(linearToSrgb(0.001f) == doctest::Approx(0.01292f).epsilon(0.001)); // the straight part near black
    CHECK(linearToSrgb(-1.0f) == 0.0f);                                       // out of range is cut
    CHECK(linearToSrgb(7.0f) == doctest::Approx(1.0f));
}

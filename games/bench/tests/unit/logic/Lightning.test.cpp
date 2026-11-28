// Tests of the lightning: its range, that it is the same for the same time and seed, that it strikes in every window and is dark most of the time.
#include <doctest/doctest.h>

#include "Lightning.hpp"

using namespace Bench;

TEST_CASE("the flash stays between 0 and 1, and is the same for the same time and seed")
{
    for (double t = -1.0; t < 60.0; t += 0.01) {
        const float f = lightningFlash(t, 4);
        CHECK(f >= 0.0f);
        CHECK(f <= 1.0f);
        CHECK(f == lightningFlash(t, 4));
    }
}

TEST_CASE("every window of five seconds has a strike, and most of the time it is dark")
{
    for (int w = 0; w < 12; ++w) {
        float peak = 0.0f;
        for (double t = w * 5.0; t < w * 5.0 + 5.0; t += 0.005) peak = std::max(peak, lightningFlash(t, 2));
        CHECK(peak > 0.5f);
    }
    int dark = 0, total = 0;
    for (double t = 0.0; t < 100.0; t += 0.05) {
        ++total;
        dark += lightningFlash(t, 2) < 0.05f ? 1 : 0;
    }
    CHECK(dark > total * 7 / 10);
}

TEST_CASE("another seed strikes at other times")
{
    bool differs = false;
    for (double t = 0.0; t < 20.0; t += 0.05) differs = differs || lightningFlash(t, 1) != lightningFlash(t, 9);
    CHECK(differs);
}

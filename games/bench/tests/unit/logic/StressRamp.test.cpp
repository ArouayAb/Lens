// Tests of the stress ramp's logic: the scales, applying a scale to a count, when the ramp goes on and when it stops, and what is said to limit.
#include <doctest/doctest.h>

#include "StressRamp.hpp"

using namespace Bench;

TEST_CASE("the scales go up, and one of them is the reference load")
{
    const std::vector<float>& scales = rampScales();
    REQUIRE(scales.size() >= 4);
    bool hasOne = false;
    for (size_t i = 0; i < scales.size(); ++i) {
        hasOne = hasOne || scales[i] == 1.0f;
        if (i > 0) CHECK(scales[i] > scales[i - 1]);
    }
    CHECK(hasOne);
}

TEST_CASE("a count is scaled and rounded, and is never less than one")
{
    CHECK(scaledCount(6000, 1.0f) == 6000);
    CHECK(scaledCount(6000, 2.0f) == 12000);
    CHECK(scaledCount(3, 0.5f) == 2);
    CHECK(scaledCount(1, 0.1f) == 1);
    CHECK(scaledCount(0, 3.0f) == 1);
    CHECK(scaledCount(100, -1.0f) == 1);
}

TEST_CASE("the ramp goes on until the scene measures more than the break factor times its reference, or the scales end")
{
    const size_t last = rampScales().size() - 1;
    CHECK(nextRampIndex(0, 10.0, 10.0) == 1u);
    CHECK(nextRampIndex(2, 10.0 * breakFactor, 10.0) == 3u); // exactly at the factor is still good
    CHECK_FALSE(nextRampIndex(2, 10.0 * breakFactor + 0.01, 10.0).has_value());
    CHECK_FALSE(nextRampIndex(last, 1.0, 10.0).has_value());
    CHECK(nextRampIndex(0, 1e9, 0.0) == 1u); // not calibrated: nothing to break against, so the scales run
}

TEST_CASE("a frame is limited by the GPU when it is most of the frame, and by the CPU otherwise")
{
    CHECK(std::string(limitedBy(10.0, 9.0)) == "GPU");
    CHECK(std::string(limitedBy(10.0, 3.0)) == "CPU");
    CHECK(std::string(limitedBy(0.0, 0.0)) == "CPU");
}

TEST_CASE("the report says, for each scene, how far it held and what limited it")
{
    const std::string text = rampReport({{"avalanche", 2.0f, true, "CPU"}, {"storm", 8.0f, false, "GPU"}, {"patrol", 0.0f, true, "CPU"}});
    CHECK(text.find("avalanche") != std::string::npos);
    CHECK(text.find("holds up to 2.0x") != std::string::npos);
    CHECK(text.find("did not break up to 8.0x") != std::string::npos);
    CHECK(text.find("broke at the first load") != std::string::npos);
    CHECK(text.find("CPU") != std::string::npos);
    CHECK(text.find("GPU") != std::string::npos);
}

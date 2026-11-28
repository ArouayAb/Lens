// Tests of HitchDetector: which frames are called hitches, with a fixed threshold and with the automatic one.
#include <doctest/doctest.h>

#include "engine/profiling/HitchDetector.hpp"

using namespace Lens::Internal;

namespace {

    // Feeds `count` frames of `milliseconds` each.
    void feed(HitchDetector& detector, size_t count, double milliseconds)
    {
        for (size_t i = 0; i < count; ++i) CHECK_FALSE(detector.check(milliseconds));
    }

} // namespace

TEST_CASE("a fixed threshold calls every frame longer than it a hitch, from the very first frame")
{
    HitchDetector detector;
    detector.setThreshold(20.0);
    CHECK_FALSE(detector.check(19.9));
    CHECK_FALSE(detector.check(20.0)); // longer than, not as long as
    CHECK(detector.check(20.1));
    CHECK(detector.thresholdMs() == 20.0);
}

TEST_CASE("the automatic threshold is twice the median of the recent frames")
{
    HitchDetector detector;
    feed(detector, 60, 10.0);
    CHECK_FALSE(detector.check(19.9));
    CHECK(detector.thresholdMs() == doctest::Approx(20.0));
    CHECK(detector.check(25.0));
}

TEST_CASE("the automatic threshold is never below 8 ms, so a fast game is not bothered by frames of 3 ms that took 7")
{
    HitchDetector detector;
    feed(detector, 60, 1.0);
    CHECK_FALSE(detector.check(7.9));
    CHECK(detector.thresholdMs() == doctest::Approx(HitchDetector::minimumAutomaticMs));
    CHECK(detector.check(8.5));
}

TEST_CASE("no hitch is found while the first frames are still coming, however slow")
{
    HitchDetector detector;
    for (size_t i = 0; i < HitchDetector::warmupFrames; ++i) {
        CHECK_FALSE(detector.check(i == 5 ? 500.0 : 10.0));
        CHECK(detector.thresholdMs() == 0.0);
    }
    CHECK(detector.check(500.0)); // the frame after the warm-up is judged
}

TEST_CASE("a few hitches do not raise what is normal: the median ignores them")
{
    HitchDetector detector;
    feed(detector, 100, 10.0);
    for (int i = 0; i < 10; ++i) CHECK(detector.check(100.0)); // ten slow frames in a row, among 100 usual ones
    CHECK(detector.check(30.0));                               // still a hitch: the threshold stayed near 20
    CHECK(detector.thresholdMs() < 25.0);
}

TEST_CASE("the threshold follows the game when what is normal changes")
{
    HitchDetector detector;
    feed(detector, 60, 10.0);
    for (size_t i = 0; i < HitchDetector::windowSize + 10; ++i) detector.check(40.0); // the game got heavier, for good
    CHECK_FALSE(detector.check(70.0));
    CHECK(detector.thresholdMs() == doctest::Approx(80.0));
}

TEST_CASE("a threshold of zero or less means automatic again")
{
    HitchDetector detector;
    detector.setThreshold(5.0);
    CHECK(detector.check(6.0));
    detector.setThreshold(-1.0);
    feed(detector, 60, 10.0);
    CHECK_FALSE(detector.check(15.0));
    CHECK(detector.thresholdMs() == doctest::Approx(20.0));
}

// Tests of the scores: the reference is 10,000, faster is more, and the whole is a weighted geometric mean.
#include <doctest/doctest.h>

#include <cmath>
#include "Scoring.hpp"

using namespace Bench;

TEST_CASE("a scene as fast as the reference scores 10,000, twice as fast 20,000, half as fast 5,000")
{
    CHECK(referenceScore == 10000.0);
    CHECK(sceneScore(16.0, 16.0) == doctest::Approx(10000.0));
    CHECK(sceneScore(8.0, 16.0) == doctest::Approx(20000.0));
    CHECK(sceneScore(32.0, 16.0) == doctest::Approx(5000.0));
}

TEST_CASE("a scene that was not measured, or has no reference, scores nothing")
{
    CHECK(sceneScore(0.0, 16.0) == 0.0);
    CHECK(sceneScore(-1.0, 16.0) == 0.0);
    CHECK(sceneScore(16.0, 0.0) == 0.0);
    CHECK(sceneScore(std::nan(""), 16.0) == 0.0);
}

TEST_CASE("the geometric mean of equal scores is that score, whatever the weights")
{
    CHECK(weightedGeometricMean({{10000.0, 1.0}, {10000.0, 2.0}, {10000.0, 0.5}}) == doctest::Approx(10000.0));
    CHECK(weightedGeometricMean({{7000.0, 3.0}}) == doctest::Approx(7000.0));
}

TEST_CASE("it is the geometric mean: 4,000 and 16,000 make 8,000, not 10,000, and a weight pulls toward its score")
{
    CHECK(weightedGeometricMean({{4000.0, 1.0}, {16000.0, 1.0}}) == doctest::Approx(8000.0));
    const double pulled = weightedGeometricMean({{4000.0, 3.0}, {16000.0, 1.0}});
    CHECK(pulled == doctest::Approx(std::pow(4000.0, 0.75) * std::pow(16000.0, 0.25)));
    CHECK(pulled < 8000.0); // toward the scene that counts three times
}

TEST_CASE("one scene twice as fast lifts the whole by the same factor whatever the others scored")
{
    const double slow = weightedGeometricMean({{3000.0, 1.0}, {9000.0, 1.0}, {20000.0, 1.0}});
    const double fast = weightedGeometricMean({{6000.0, 1.0}, {9000.0, 1.0}, {20000.0, 1.0}});
    const double slow2 = weightedGeometricMean({{3000.0, 1.0}, {90000.0, 1.0}, {200.0, 1.0}});
    const double fast2 = weightedGeometricMean({{6000.0, 1.0}, {90000.0, 1.0}, {200.0, 1.0}});
    CHECK(fast / slow == doctest::Approx(std::pow(2.0, 1.0 / 3.0)));
    CHECK(fast2 / slow2 == doctest::Approx(fast / slow));
}

TEST_CASE("nothing, a score of 0 or weights of 0 make 0")
{
    CHECK(weightedGeometricMean({}) == 0.0);
    CHECK(weightedGeometricMean({{10000.0, 1.0}, {0.0, 1.0}}) == 0.0);
    CHECK(weightedGeometricMean({{10000.0, 0.0}}) == 0.0);
}

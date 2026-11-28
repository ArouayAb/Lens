// Tests of OverheadAnalysis: the paired estimate and its interval, the noise floor from an A/A run, the scaling fit (with an O(n) cost injected on purpose), and the gate against the history.
#include <doctest/doctest.h>

#include <vector>
#include "engine/overhead/OverheadAnalysis.hpp"

using namespace Lens::Internal;

namespace {

    // `rounds` values around `level`, moved by a repeatable wobble of +/- `noise` (no random numbers: the test must give the same answer everywhere).
    std::vector<double> rounds(size_t count, double level, double noise, size_t phase = 0)
    {
        std::vector<double> values(count);
        for (size_t i = 0; i < count; ++i) values[i] = level + noise * (static_cast<double>((i * 7 + phase) % 11) / 5.0 - 1.0);
        return values;
    }

} // namespace

TEST_CASE("a variant that costs a fixed amount more has a mean difference of that amount and an interval around it")
{
    const OverheadEstimate estimate = estimateOverhead(rounds(30, 1.0, 0.01), rounds(30, 1.5, 0.01, 3));
    CHECK(estimate.pairs == 30);
    CHECK(estimate.mean == doctest::Approx(0.5).epsilon(0.02));
    CHECK(estimate.interval.contains(estimate.mean));
    CHECK_FALSE(estimate.interval.contains(0.0));
}

TEST_CASE("the same numbers give the same interval every time")
{
    const std::vector<double> a = rounds(20, 1.0, 0.1);
    const std::vector<double> b = rounds(20, 1.1, 0.1, 5);
    const OverheadEstimate first = estimateOverhead(a, b);
    const OverheadEstimate second = estimateOverhead(a, b);
    CHECK(first.interval.low == second.interval.low);
    CHECK(first.interval.high == second.interval.high);
}

TEST_CASE("an A/A run (the same thing against itself) has an interval around zero, and its reach is the noise floor")
{
    const std::vector<double> a = rounds(40, 2.0, 0.05);
    const std::vector<double> b = rounds(40, 2.0, 0.05, 4);
    const OverheadEstimate sameAgainstSame = estimateOverhead(a, b);
    CHECK(sameAgainstSame.interval.contains(0.0));
    const double noise = noiseFloor(sameAgainstSame);
    CHECK(noise >= std::abs(sameAgainstSame.mean));
    CHECK(noise < 0.1);
}

TEST_CASE("a difference inside the noise is not measurable, a clear one is")
{
    const double noise = noiseFloor(estimateOverhead(rounds(40, 2.0, 0.05), rounds(40, 2.0, 0.05, 4)));
    CHECK_FALSE(isMeasurable(estimateOverhead(rounds(40, 2.0, 0.05), rounds(40, 2.0, 0.05, 9)), noise));
    CHECK(isMeasurable(estimateOverhead(rounds(40, 2.0, 0.05), rounds(40, 2.5, 0.05, 4)), noise));
    CHECK(isMeasurable(estimateOverhead(rounds(40, 2.5, 0.05), rounds(40, 2.0, 0.05, 4)), noise)); // a saving is measurable too
}

TEST_CASE("a difference the interval separates from zero, but the noise floor is larger than, is not measurable")
{
    const OverheadEstimate small = estimateOverhead(rounds(40, 2.0, 0.001), rounds(40, 2.01, 0.001, 2));
    CHECK_FALSE(small.interval.contains(0.0));
    CHECK_FALSE(isMeasurable(small, 0.5));
}

TEST_CASE("bad input is refused with a reason")
{
    const std::vector<double> three(3, 1.0);
    const std::vector<double> two(2, 1.0);
    const std::vector<double> one(1, 1.0);
    CHECK_THROWS_AS(static_cast<void>(estimateOverhead(three, two)), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(estimateOverhead(one, one)), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(estimateOverhead(std::span<const double>{}, std::span<const double>{})), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(estimateOverhead(three, three, {10, 0.95, 1})), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(estimateOverhead(three, three, {1000, 1.0, 1})), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(estimateOverhead(three, three, {1000, 0.2, 1})), std::invalid_argument);
}

TEST_CASE("a flat cost fits a slope of zero and passes the Flat class")
{
    const std::vector<double> sizes{100, 100, 1000, 1000, 10000, 10000};
    const std::vector<double> overheads{0.011, 0.009, 0.010, 0.012, 0.009, 0.011};
    const ScalingFit fit = fitScaling(sizes, overheads);
    CHECK(fit.slopeInterval.contains(0.0));
    CHECK(scalingMatches(fit, CostClass::Flat));
    CHECK(scalingMatches(fit, CostClass::Linear));
}

TEST_CASE("an O(n) cost injected on purpose fails the Flat class, though every value looks small")
{
    const std::vector<double> sizes{100, 100, 1000, 1000, 10000, 10000};
    std::vector<double> overheads;
    for (const double size : sizes) overheads.push_back(0.010 + 0.000002 * size); // 2 ns for each object: 0.03 ms at the largest size
    const ScalingFit fit = fitScaling(sizes, overheads);
    CHECK(fit.slope == doctest::Approx(0.000002).epsilon(0.01));
    CHECK(fit.intercept == doctest::Approx(0.010).epsilon(0.05));
    CHECK_FALSE(scalingMatches(fit, CostClass::Flat));
    CHECK(scalingMatches(fit, CostClass::Linear)); // Deep may cost in proportion to what was asked
}

TEST_CASE("a fit needs three points and two different sizes")
{
    CHECK_THROWS_AS(static_cast<void>(fitScaling(std::vector<double>{1, 2}, std::vector<double>{1, 2})), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(fitScaling(std::vector<double>{5, 5, 5}, std::vector<double>{1, 2, 3})), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(fitScaling(std::vector<double>{1, 2, 3}, std::vector<double>{1, 2})), std::invalid_argument);
}

TEST_CASE("the gate fails a rise beyond the noise and passes a rise inside it or a fall")
{
    CHECK(regressedAgainstHistory(0.30, 0.10, 0.05));
    CHECK_FALSE(regressedAgainstHistory(0.12, 0.10, 0.05));
    CHECK_FALSE(regressedAgainstHistory(0.05, 0.10, 0.05));
    CHECK_FALSE(regressedAgainstHistory(0.15, 0.10, 0.05)); // exactly the noise floor is not beyond it
}

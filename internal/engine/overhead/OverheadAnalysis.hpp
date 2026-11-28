#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace Lens::Internal {

    // The arithmetic of the overhead method (decision #162, ticket #167 (overhead method)). Overhead is never a single wall-clock difference, because at the scale of microseconds that is mostly noise. It is the
    // mean of paired differences (the same round run with and without the thing, interleaved in one session) with a confidence interval, judged against an A/A run (the same thing against itself) that measures the noise.
    // Everything here is plain arithmetic on numbers, with a fixed seed, so the same numbers always give the same answer.

    struct Interval {
        double low{0.0};
        double high{0.0};
        [[nodiscard]] bool contains(double value) const { return low <= value && value <= high; }
    };

    struct OverheadOptions {
        size_t resamples{2000};
        double confidence{0.95};
        uint64_t seed{1};
    };

    struct OverheadEstimate {
        double mean{0.0};   // the mean of (variant - baseline), in the unit of the samples
        Interval interval;  // the confidence interval of that mean
        size_t pairs{0};
    };

    // The paired differences variant[i] - baseline[i]. Throws std::invalid_argument when the two lists differ in length, hold fewer than 2 pairs, or the options are out of range.
    [[nodiscard]] OverheadEstimate estimateOverhead(std::span<const double> baseline, std::span<const double> variant, const OverheadOptions& options = {});

    // How far the A/A run's interval reaches from zero: what two identical runs differ by on this machine, today.
    [[nodiscard]] double noiseFloor(const OverheadEstimate& sameAgainstSame);

    // The overhead can be told from the noise when its interval leaves zero and its mean is larger than the noise floor. Otherwise "no measurable overhead".
    [[nodiscard]] bool isMeasurable(const OverheadEstimate& estimate, double noise);

    // How the overhead of a mode may grow with the size of the scene (entities, lights, draw calls): Armed and Watch must stay flat, Deep may cost in proportion to what was asked for.
    enum class CostClass { Flat, Linear };

    struct ScalingFit {
        double slope{0.0};     // overhead per unit of scene size
        double intercept{0.0};
        Interval slopeInterval; // confidence interval of the slope
    };

    // Fits overhead[i] against size[i] by least squares, with an interval from resampling the points. Needs at least 3 points and 2 different sizes (throws std::invalid_argument otherwise).
    [[nodiscard]] ScalingFit fitScaling(std::span<const double> sizes, std::span<const double> overheads, const OverheadOptions& options = {});

    // Whether the fit respects the cost class: a Flat class fails when the whole interval of the slope is above zero (it grows with the scene, however small the values look).
    [[nodiscard]] bool scalingMatches(const ScalingFit& fit, CostClass costClass);

    // The gate against the history: the current mean regressed when it is above the previous one by more than the noise floor.
    [[nodiscard]] bool regressedAgainstHistory(double current, double previous, double noise);

} // Lens::Internal

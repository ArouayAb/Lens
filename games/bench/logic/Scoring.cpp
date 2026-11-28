#include "Scoring.hpp"

#include <cmath>

namespace Bench {

    double sceneScore(double measured, double reference)
    {
        if (!(measured > 0.0) || !(reference > 0.0)) return 0.0;
        return reference / measured * referenceScore;
    }

    double weightedGeometricMean(const std::vector<WeightedScore>& scores)
    {
        double weights = 0.0;
        for (const WeightedScore& s : scores) {
            if (!(s.score > 0.0)) return 0.0;
            weights += s.weight;
        }
        if (!(weights > 0.0)) return 0.0;
        double logSum = 0.0;
        for (const WeightedScore& s : scores) logSum += s.weight * std::log(s.score);
        return std::exp(logSum / weights);
    }

} // Bench

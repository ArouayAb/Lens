#pragma once

#include <string>
#include <vector>

namespace Bench {

    // What a reference run scores in every scene: the machine the benchmark is calibrated on, at the preset and resolution it was calibrated at, is 10,000 (the overall score is the same
    // weighted mean of the scenes' scores, so it is 10,000 too).
    inline constexpr double referenceScore = 10000.0;

    // The score of one scene: how much faster than the reference it was, times the score of the reference. `measured` and `reference` are what the scene measures (the time of a step, of a
    // frame: a smaller number is better). Twice as fast is twice the score; a scene that cannot be measured (0 or less) scores 0.
    [[nodiscard]] double sceneScore(double measured, double reference);

    struct WeightedScore {
        double score;
        double weight;
    };

    // The weighted geometric mean: the product of the scores, each to the power of its share of the weights. A scene that is twice as fast gives the same lift in the whole whatever the others
    // score, and one bad scene cannot be made up for by a good one the way an average allows. Empty, or with a score of 0 or less, is 0.
    [[nodiscard]] double weightedGeometricMean(const std::vector<WeightedScore>& scores);

} // Bench

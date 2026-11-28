#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace Bench {

    // The stress ramp: a scene is run again and again with more load (its counts times a scale) until it measures `breakFactor` times worse than the reference, and the report says how far it
    // got and what limited it. This is the logic of it, apart from the engine so that it is tested.
    inline constexpr double breakFactor = 2.0;

    // The scales a ramp goes through, in order.
    [[nodiscard]] const std::vector<float>& rampScales();

    // `base` times `scale`, rounded, and never less than 1 (a scene with nothing in it measures nothing): how a scene applies the load of a run to a count of its own.
    [[nodiscard]] size_t scaledCount(size_t base, float scale);

    // After the scale at `index` measured `measured` (the reference is `reference`; 0 means not calibrated): the index of the next scale to run, or nothing when the ramp is over (it broke, or the
    // scales ran out).
    [[nodiscard]] std::optional<size_t> nextRampIndex(size_t index, double measured, double reference);

    // What held a frame back: "GPU" when the GPU's part is most of the frame, "CPU" otherwise.
    [[nodiscard]] const char* limitedBy(double frameMs, double gpuMs);

    // What the ramp of a scene found.
    struct RampResult {
        std::string scene;
        float lastGoodScale{0.0f};   // the biggest scale that stayed under the break (0 if even the first broke)
        bool broke{false};           // false: the scales ran out before it broke
        std::string limit;           // "GPU" or "CPU", at the scale that broke (or the last one)
    };

    // The report of a ramp, for the console: one line a scene.
    [[nodiscard]] std::string rampReport(const std::vector<RampResult>& results);

} // Bench

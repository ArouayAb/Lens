#pragma once

#include <string>
#include <vector>

namespace Bench {

    // What the reference machine measured in each scene (see `tools/calibrate_bench.py`, which writes References.inc): the Apple M4 Pro at the `ultra` preset, 1080p, windowed, release, on AC power. A scene
    // scores 10,000 when it measures this much (frame milliseconds, or the milliseconds of a physics step). 0 for a scene that was not calibrated.
    [[nodiscard]] double referenceFor(const std::string& scene);

    // The scenes that have a reference.
    [[nodiscard]] std::vector<std::string> calibratedScenes();

} // Bench

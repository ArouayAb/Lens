#include "References.hpp"

#include <utility>

namespace Bench {

    namespace {

        struct Reference {
            const char* scene;
            double measured;
        };

        // Written by tools/calibrate_bench.py: the median of the runs, scene by scene.
        constexpr Reference references[] = {
#include "References.inc"
        };

    } // namespace

    double referenceFor(const std::string& scene)
    {
        for (const Reference& r : references) {
            if (scene == r.scene) return r.measured;
        }
        return 0.0;
    }

    std::vector<std::string> calibratedScenes()
    {
        std::vector<std::string> names;
        for (const Reference& r : references) names.emplace_back(r.scene);
        return names;
    }

} // Bench

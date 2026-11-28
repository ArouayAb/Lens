#include "StressRamp.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Bench {

    const std::vector<float>& rampScales()
    {
        static const std::vector<float> scales = {0.5f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f};
        return scales;
    }

    size_t scaledCount(size_t base, float scale)
    {
        const double value = std::round(static_cast<double>(base) * static_cast<double>(std::max(scale, 0.0f)));
        return std::max<size_t>(1, static_cast<size_t>(value));
    }

    std::optional<size_t> nextRampIndex(size_t index, double measured, double reference)
    {
        if (reference > 0.0 && measured > reference * breakFactor) return std::nullopt;
        if (index + 1 >= rampScales().size()) return std::nullopt;
        return index + 1;
    }

    const char* limitedBy(double frameMs, double gpuMs)
    {
        return frameMs > 0.0 && gpuMs >= frameMs * 0.6 ? "GPU" : "CPU";
    }

    std::string rampReport(const std::vector<RampResult>& results)
    {
        std::string out = "Stress ramp (each scene is run with more load until it is twice as slow as the reference)\n";
        for (const RampResult& r : results) {
            char line[160];
            if (r.lastGoodScale <= 0.0f) std::snprintf(line, sizeof(line), "  %-12s broke at the first load, limited by the %s\n", r.scene.c_str(), r.limit.c_str());
            else if (r.broke) std::snprintf(line, sizeof(line), "  %-12s holds up to %.1fx the reference load, then breaks: limited by the %s\n", r.scene.c_str(), static_cast<double>(r.lastGoodScale), r.limit.c_str());
            else std::snprintf(line, sizeof(line), "  %-12s did not break up to %.1fx the reference load (the %s is the busier)\n", r.scene.c_str(), static_cast<double>(r.lastGoodScale), r.limit.c_str());
            out += line;
        }
        return out;
    }

} // Bench

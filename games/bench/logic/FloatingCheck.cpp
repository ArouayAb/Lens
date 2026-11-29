#include "FloatingCheck.hpp"

#include <algorithm>

namespace Bench {

    std::vector<FloatingProp> findFloating(const std::vector<PlacedProp>& props, float tolerance)
    {
        std::vector<FloatingProp> floating;
        for (const PlacedProp& prop : props) {
            const float height = prop.lowestY - prop.groundY;
            if (height > tolerance) floating.push_back({prop.name, height});
        }
        std::sort(floating.begin(), floating.end(), [](const FloatingProp& a, const FloatingProp& b) { return a.height > b.height; });
        return floating;
    }

} // Bench

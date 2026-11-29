#pragma once

#include <string>
#include <vector>

namespace Bench {

    // A prop that was placed on the ground: where the ground was, and where the lowest point of the thing really is in the world.
    struct PlacedProp {
        std::string name;
        float groundY{0.0f};
        float lowestY{0.0f};
    };

    struct FloatingProp {
        std::string name;
        float height{0.0f};   // how far above the ground its lowest point is, in metres
    };

    // How far above the ground a prop may be before it counts as floating, in metres: a prop rests on the ground within 5 cm.
    inline constexpr float floatingTolerance = 0.05f;

    // The props whose lowest point is more than `tolerance` above the ground they were placed on, the highest first.
    [[nodiscard]] std::vector<FloatingProp> findFloating(const std::vector<PlacedProp>& props, float tolerance = floatingTolerance);

} // Bench

#pragma once

#include <cstdint>
#include <lens/core/Math.hpp>
#include <vector>

namespace Collector {

    // A hazard slides back and forth along a straight line on the ground.
    struct HazardPath {
        Lens::Vec2 from;
        Lens::Vec2 to;
        float speed{3.0f};  // units per second
        float phase{0.0f};  // where on the line it is at time 0, in trips (0 = at `from`, 1 = at `to`)

        // Where the hazard is at a given time. A pure function of time, so it is the same everywhere it is asked.
        [[nodiscard]] Lens::Vec2 positionAt(float time) const;
    };

    struct LevelConfig {
        float halfExtent{9.0f};          // the arena is a square, this far from the centre to each edge
        int coins{8};
        int hazards{4};
        float coinSpacing{2.2f};         // coins keep this distance from each other
        float startClearance{2.5f};      // and from where the player starts
        float hazardSpeedMin{2.5f};
        float hazardSpeedMax{4.5f};
    };

    // Everything that decides where things are. Plain data: the game turns it into entities.
    struct LevelLayout {
        float halfExtent{0.0f};
        Lens::Vec2 playerStart;
        std::vector<Lens::Vec2> coins;
        std::vector<HazardPath> hazards;
    };

    // Builds a level. The same seed and configuration always give the same layout.
    [[nodiscard]] LevelLayout generateLevel(const LevelConfig& config, uint32_t seed);

} // Collector

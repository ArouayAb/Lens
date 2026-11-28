#pragma once

#include <cstddef>
#include <lens/core/Math.hpp>
#include <random>
#include <vector>
#include "Options.hpp"

namespace Bench {

    // The routes the guards of the Patrol walk: closed loops of waypoints in the yard. Pure arithmetic, so it is tested without an engine.
    struct Route {
        std::vector<Lens::Vec3> points; // the loop: after the last one comes the first
        float length{0.0f};             // all the way round
    };

    struct PatrolArea {
        float x0, z0, x1, z1; // the rectangle the routes stay in
        float y;              // the height they walk at
    };

    // How many guards, and how many drones, a preset sends out.
    [[nodiscard]] size_t guardCount(Preset preset);
    [[nodiscard]] size_t droneCount(Preset preset);

    // A loop of `points` waypoints (at least 3) around a random centre in the area, each at a random angle step and distance, so it is a rough circle. Never leaves the area.
    [[nodiscard]] Route makeRoute(const PatrolArea& area, int points, float radius, std::mt19937& random);

    // Where a walker is after going `distance` metres along the loop from its first point (any distance: the loop repeats), and the unit direction it is going.
    struct OnRoute {
        Lens::Vec3 position;
        Lens::Vec3 direction;
    };
    [[nodiscard]] OnRoute alongRoute(const Route& route, float distance);

} // Bench

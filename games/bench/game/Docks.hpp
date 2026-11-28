#pragma once

#include <memory>
#include <vector>
#include "BenchScene.hpp"
#include "Water.hpp"

namespace Bench {

    // The world of the demo: the Drowned Docks, an abandoned industrial waterfront at night, in fog. Concrete aprons and cracked yards, a photoscanned ruin and brick warehouses, cranes and stacks of
    // shipping containers, abandoned cars, street lamps and fires in barrels, and the wrecks of old ships in dark water. The scenes build it (all of it or the parts they need) and film it. Everything
    // is placed from the seed of the run, so the same seed makes the same docks. Units are metres, +y is up, the sea is to +z of the quay (which is at z = 0) and the yard and the buildings behind it.
    struct DocksLayout {
        float seaLevel{0.0f};
        float quayHeight{2.0f};           // the top of the quay above the sea
        float halfWidth{130.0f};          // the docks run from -halfWidth to +halfWidth in x
        float depth{230.0f};              // and back to -depth in z
        // The street behind the quay, from the sea toward the buildings (all z, going down): the apron to -14, a sidewalk to -18, the road to -32, a sidewalk to -38 and the fronts of the buildings.
        float apronEnd{-14.0f};
        float roadNear{-18.0f};
        float roadFar{-32.0f};
        float buildingFront{-38.0f};
        std::vector<Lens::Vec3> lamps;    // where the street lamps' lights are
        std::vector<Lens::EntityId> fires;// the lights of the fires in barrels, which flicker
        std::vector<Lens::Vec3> containers; // where the stacks of containers stand (their bases), for the physics scenes
        size_t buildings{0};
        size_t vehicles{0};
        size_t props{0};                  // furniture, litter and what grows in the cracks
        size_t plants{0};
        struct Alley {
            float x;      // the middle of the gap between two buildings
            float z;      // the middle of its length
            float width;
        };
        std::vector<Alley> alleys;        // the gaps between the buildings of the front row
        std::shared_ptr<Water> sea;       // the waves, when the sea is made: update them every frame (updateDocks)
    };

    // How much of the world to make: the beauty shots want all of it, a physics scene only the ground.
    struct DocksParts {
        bool sky{true};          // the sky, the moon, the fog
        bool sea{true};
        bool ground{true};
        bool buildings{true};    // the front row along the street
        bool backBuildings{true}; // the factory and apartment fronts behind it, and the sheds of the yard
        bool industry{true};     // cranes, tanks, towers, chimneys, the train wagon
        bool containers{true};
        bool vehicles{true};
        bool props{true};        // street furniture, litter, rubble, piles
        bool vegetation{true};   // weeds, shrubs, dead trees and moss in the cracks
        bool wrecks{true};       // the old ships in the water and the jetty
        bool lights{true};       // street lamps and fires

        // Nothing at all: a part is then switched on by name (tests, and scenes that want one thing).
        [[nodiscard]] static DocksParts none()
        {
            DocksParts parts;
            parts.sky = parts.sea = parts.ground = parts.buildings = parts.backBuildings = parts.industry = parts.containers = parts.vehicles = parts.props = parts.vegetation = parts.wrecks = parts.lights = false;
            return parts;
        }
    };

    // The parts for a scene that is about something else than the buildings (the physics and the patrol): the sky, the sea, the ground, the lamps, with the yard left bare.
    [[nodiscard]] inline DocksParts bareYardParts()
    {
        DocksParts parts;
        parts.buildings = parts.backBuildings = parts.vehicles = parts.props = parts.vegetation = parts.containers = parts.wrecks = parts.industry = false;
        return parts;
    }

    // Adds the making of the parts to `plan`, as steps with labels for the loading screen. The entities are kept in the context (they go with the scene). The layout is filled in as the steps run.
    // The context must stay as long as the plan does.
    std::shared_ptr<DocksLayout> planDocks(SceneContext& context, BuildPlan& plan, const DocksParts& parts = {});

    // Moves what moves, at `time` seconds into the scene: the waves, the ships that float, the fires.
    void updateDocks(DocksLayout& layout, SceneContext& context, double time);

    // The street: ground, buildings, vehicles, furniture, litter and overgrowth, planned by Street.cpp (planDocks calls it).
    void planStreet(SceneContext& context, BuildPlan& plan, const std::shared_ptr<DocksLayout>& layout, const DocksParts& parts);

    // The same as planDocks, all at once (for tests, and for scenes made without a screen).
    DocksLayout buildDocks(SceneContext& context, const DocksParts& parts = {});

    // The fire a barrel gives at `time`: a flicker around 1 (never below 0.45), different for every `seed`. Pure, so that tests can hold it to its range.
    [[nodiscard]] float fireFlicker(double time, unsigned seed);

} // Bench

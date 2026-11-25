#pragma once

#include <lens/engine/Assets.hpp>
#include <lens/engine/Model.hpp>
#include <lens/engine/Scene.hpp>
#include <vector>

namespace Lens::Engine {

    // The entities of the demo: a spinning cube, a small cube circling it, a floor, a camera and a light.
    struct DemoScene {
        Entity spinning{NullEntity};
        Entity circling{NullEntity};
        Entity floor{NullEntity};
        Entity camera{NullEntity};
        Entity light{NullEntity};
    };

    // Creates the demo's meshes and materials and fills the scene.
    DemoScene buildDemoScene(Assets& assets, Scene& scene);

    // Puts an imported model on the demo's floor, behind the cubes, where the camera sees all of it.
    std::vector<Entity> placeModelOnDemoFloor(Scene& scene, const Model& model);

    // Moves the demo's entities to where they are at `time` seconds. The animation is a pure function of time,
    // which keeps renders reproducible.
    void animateDemoScene(Scene& scene, const DemoScene& demo, double time);

} // Lens::Engine

#pragma once

#include <lens/engine/Assets.hpp>
#include <lens/engine/Scene.hpp>
#include <lens/platform/Input.hpp>

namespace Lens::Engine {

    // What the application hands to update callbacks and plugins each frame.
    struct UpdateContext {
        double deltaTime; // seconds since the previous frame
        double time;      // seconds since the application started running
        Scene& scene;
        Assets& assets;
        const Platform::Input& input;
    };

} // Lens::Engine

#pragma once

#include "engine/scene/DebugDrawImpl.hpp"
#include "engine/scene/SceneImpl.hpp"

namespace Lens::Internal {

    // Draws every collider of the scene as lines for one frame (green for solid ones, yellow for triggers), placed in the world as the physics sees them. The
    // engine does it while the debug shapes are on, so what things touch is what you see.
    void drawColliders(const SceneImpl& scene, DebugDrawImpl& debug);

} // Lens::Internal

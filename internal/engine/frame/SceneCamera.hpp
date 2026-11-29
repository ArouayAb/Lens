#pragma once

#include "engine/frame/CameraMath.hpp"

namespace Lens::Internal {

    class SceneImpl;

    // The camera the scene draws from: its active camera entity, in the world (under whatever it hangs from), or the default camera when the scene has none.
    [[nodiscard]] Camera sceneCamera(const SceneImpl& scene);

} // Lens::Internal

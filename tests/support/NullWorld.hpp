#pragma once

// Worlds for tests of the internals: everything a test needs, on the null backend, wired the way the engine wires it.

#include <memory>
#include "engine/AssetsImpl.hpp"
#include "engine/Renderer.hpp"
#include "engine/SceneImpl.hpp"
#include "engine/SceneLoader.hpp"
#include "engine/ScriptSystem.hpp"
#include "platform/InputImpl.hpp"
#include "rhi/null/NullDevice.hpp"
#include "TestResources.hpp"

namespace LensTest {

    using namespace Lens;
    using namespace Lens::Internal;

    // A device, assets, a registry with the built-in scripts and an empty scene. The scene is declared last so
    // that it is destroyed first (scripts may refer to the others).
    struct World {
        Rhi::Null::NullDevice device;
        AssetsImpl assets{device};
        ScriptRegistryImpl registry;
        InputImpl input;
        SceneImpl scene{assets, registry};

        World() { registerBuiltinScripts(registry); }
        void update(double deltaTime, double time) { updateScripts(scene, assets, input, deltaTime, time); }
        void addScript(Entity entity, const char* name, const ScriptParams& params)
        {
            scene.addScript(entity, registry.create(name, params));
        }
    };

    // Everything a renderer test needs: a null device, an offscreen target, assets, the demo scene and a renderer.
    // Members are destroyed in reverse order, so the renderer goes first and the device last.
    struct NullWorld {
        Rhi::Null::NullDevice device;
        std::unique_ptr<Rhi::OffscreenTarget> target = device.createOffscreenTarget({640, 360});
        AssetsImpl assets{device};
        ScriptRegistryImpl registry;
        SceneImpl scene{assets, registry};
        Renderer renderer{device, *target, assets};

        NullWorld()
        {
            registerBuiltinScripts(registry);
            loadSceneFile(demoScene, scene, assets, registry);
        }
    };

} // namespace LensTest

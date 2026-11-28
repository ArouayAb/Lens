#pragma once

// Worlds for tests of the internals: everything a test needs, on the null backend, wired the way the engine wires it.

#include <memory>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/render/Renderer.hpp"
#include "engine/scene/SceneImpl.hpp"
#include "engine/scene/SceneLoader.hpp"
#include "engine/scene/EntitySystem.hpp"
#include "platform/input/InputImpl.hpp"
#include "rhi/null/NullDevice.hpp"
#include "data/TestResources.hpp"

namespace LensTest {

    // Changes some of a renderer's settings and leaves the rest as they are: changeSettings(renderer, [](RenderSettings& s) { s.hdr = false; }).
    template<typename Change>
    void changeSettings(Lens::Internal::Renderer& renderer, Change change)
    {
        Lens::Internal::RenderSettings settings = renderer.settings();
        change(settings);
        renderer.setSettings(settings);
    }

    using namespace Lens;
    using namespace Lens::Internal;

    // A device, assets, a registry with the built-in entity types and an empty scene. The scene is declared last so
    // that it is destroyed first (entities may refer to the others).
    struct World {
        Rhi::Null::NullDevice device;
        AssetsImpl assets{device};
        EntityTypeRegistry registry;
        InputImpl input;
        SceneImpl scene{assets, registry};

        World() { registerBuiltinEntities(registry); }
        void update(double deltaTime, double time) { updateEntities(scene, assets, input, deltaTime, time); }
        void attach(EntityId entity, const char* name, const Properties& params)
        {
            scene.attach(entity, registry.create(name, params));
        }
    };

    // Everything a renderer test needs: a null device, an offscreen target, assets, the demo scene and a renderer.
    // Members are destroyed in reverse order, so the renderer goes first and the device last.
    struct NullWorld {
        Rhi::Null::NullDevice device;
        std::unique_ptr<Rhi::OffscreenTarget> target = device.createOffscreenTarget({640, 360});
        AssetsImpl assets{device};
        EntityTypeRegistry registry;
        SceneImpl scene{assets, registry};
        Renderer renderer{device, *target, assets};

        // The renderer draws one call for each object, as the draw counts of the tests that use this world count them: the engine draws objects that share a mesh and a material together
        // (graphics.instancing), and the tests of that turn it on with `changeSettings`. The same for the sun's shadow: one cascade, so a caster is one draw (the cascades have tests of their own).
        NullWorld()
        {
            registerBuiltinEntities(registry);
            loadSceneFile(demoScene, scene, assets, registry);
            changeSettings(renderer, [](RenderSettings& settings) {
                settings.instancing = false;
                settings.shadowCascades = 1;
            });
        }
    };

} // namespace LensTest

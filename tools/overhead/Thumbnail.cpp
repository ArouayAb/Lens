#include "overhead/Scenario.hpp"

#include "engine/assets/AssetsImpl.hpp"
#include "engine/render/Renderer.hpp"
#include "engine/scene/EntitySystem.hpp"
#include "engine/telemetry/Telemetry.hpp"
#include "engine/thumbnail/ThumbnailRing.hpp"
#include "rhi/null/NullDevice.hpp"

using namespace Lens::Internal;

namespace Overhead {

    // --- thumbnail: the frame thumbnail (Watch) against none (Armed), in the engine's thread: the renderer's work to record the small pass and the copy, and to read the frame that came back and keep it. The GPU's own time
    // for the pass is not here (the null backend draws nothing): it is the region "Thumbnail" of the GPU timings of a real run. ---

    constexpr size_t thumbnailSceneEntities = 400; // things in the scene the renderer culls and draws
    constexpr size_t thumbnailThingsPerRow = 20;
    constexpr size_t thumbnailRingFrames = 8;

    struct ThumbnailWorld {
        Lens::Rhi::Null::NullDevice device;
        std::unique_ptr<Lens::Rhi::OffscreenTarget> target = device.createOffscreenTarget({640, 360});
        AssetsImpl assets{device};
        EntityTypeRegistry registry;
        SceneImpl scene{assets, registry};
        Telemetry core;
        ThumbnailRing ring{thumbnailRingFrames * thumbnailBytes};
        Renderer renderer{device, *target, assets};
        uint64_t frame{0};

        explicit ThumbnailWorld(bool thumbnails)
        {
            for (size_t i = 0; i < thumbnailSceneEntities; ++i) {
                const Lens::EntityId thing = scene.createEntity("Thing");
                scene.transform(thing).position = {static_cast<float>(i % thumbnailThingsPerRow), 0.0f, -static_cast<float>(i / thumbnailThingsPerRow)};
                scene.setMesh(thing, assets.cube());
            }
            renderer.setTelemetry(core, ring);
            core.setMode(thumbnails ? TelemetryMode::Watch : TelemetryMode::Armed);
            frames(thumbnailRingFrames); // the modes take effect and the pass and its buffers are made
        }
        void frames(size_t count)
        {
            for (size_t i = 0; i < count; ++i) {
                core.beginFrame(++frame);
                renderer.drawFrame(scene);
                core.endFrame();
            }
        }
    };

    Scenario thumbnailScenario()
    {
        struct State {
            ThumbnailWorld off{false};
            ThumbnailWorld on{true};
        };
        auto state = std::make_shared<State>();
        State* s = state.get();
        return {{{"watch", [s](size_t n) { s->off.frames(n); }, [s](size_t n) { s->on.frames(n); }}}, state};
    }

} // Overhead

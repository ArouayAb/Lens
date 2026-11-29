#include "overhead/Scenario.hpp"

#include <cmath>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/lighting/LightRecords.hpp"
#include "engine/scene/EntitySystem.hpp"
#include "engine/telemetry/Telemetry.hpp"
#include "rhi/null/NullDevice.hpp"

using namespace Lens::Internal;

namespace Overhead {

    // --- lights-record: what telling the choice of lights costs in Watch, against the number of lights in the scene (it must not grow: Watch is flat) ---

    constexpr size_t lightsGrid = 100;                 // lamps per row of the grid they stand in
    constexpr float lightsSpacing = 2.0f;              // metres between lamps
    constexpr float cameraStep = 0.37f;                // how far the camera moves each frame, so that lights come and go
    constexpr double cameraRange = 150.0;              // and back, over this many metres
    constexpr size_t lightSceneSizes[] = {200, 1000, 5000, 20000};

    struct LightWorld {
        Lens::Rhi::Null::NullDevice device;
        AssetsImpl assets{device};
        EntityTypeRegistry registry;
        SceneImpl scene{assets, registry};
        Telemetry core;
        LightTopics topics = registerLightTopics(core);
        std::vector<LightCandidate> scratch;
        uint64_t frame{0};

        explicit LightWorld(size_t lights)
        {
            for (size_t i = 0; i < lights; ++i) {
                const Lens::EntityId lamp = scene.createEntity("Lamp");
                scene.transform(lamp).position = {static_cast<float>(i % lightsGrid) * lightsSpacing, 3.0f, static_cast<float>(i / lightsGrid) * lightsSpacing};
                scene.setPointLight(lamp, Lens::PointLight{Lens::Color{1.0f, 1.0f, 1.0f}, 2.0f, 6.0f});
            }
        }
        void frames(size_t count, bool record)
        {
            for (size_t i = 0; i < count; ++i, ++frame) {
                const double along = std::fmod(static_cast<double>(frame) * cameraStep, 2.0 * cameraRange);
                const float x = static_cast<float>(along < cameraRange ? along : 2.0 * cameraRange - along);
                core.beginFrame(frame);
                const FrameLights lights = gatherLights(scene, Lens::Vec3{x, 1.0f, 0.0f}, scratch);
                if (record) recordLightSelection(topics, scratch, lights.pointLightCount);
                core.endFrame();
            }
        }
    };

    Scenario lightsRecordScenario()
    {
        struct State {
            std::vector<std::unique_ptr<LightWorld>> worlds;
        };
        auto state = std::make_shared<State>();
        Scenario scenario;
        for (const size_t lights : lightSceneSizes) {
            state->worlds.push_back(std::make_unique<LightWorld>(lights));
            LightWorld* world = state->worlds.back().get();
            world->core.setMode(TelemetryMode::Watch);
            world->frames(1, true); // the modes take effect, and the rooms are made
            scenario.comparisons.push_back({"lights=" + std::to_string(lights), [world](size_t n) { world->frames(n, false); }, [world](size_t n) { world->frames(n, true); }});
            scenario.sizes.push_back(static_cast<double>(lights));
        }
        scenario.state = state;
        return scenario;
    }

} // Overhead

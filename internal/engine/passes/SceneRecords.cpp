#include "engine/passes/SceneRecords.hpp"

namespace Lens::Internal {

    SceneTopics registerSceneTopics(Telemetry& core)
    {
        SceneTopics topics;
        topics.cull = &core.topics().add({"cull.drawn", SignalKind::Record, "scene", TelemetryMode::Deep, false, std::nullopt, "", "Things in view"});
        topics.lod = &core.topics().add({"lod.level", SignalKind::Record, "scene", TelemetryMode::Deep, false, std::nullopt, "", "Level of detail"});
        return topics;
    }

    void recordSceneChoice(const SceneTopics& topics, uint32_t entity, const LodChoice& choice)
    {
        LENS_RECORD(*topics.cull, [&] { return RecordFields{entity, {}}; });
        LENS_RECORD(*topics.lod, [&] { return RecordFields{entity, {static_cast<float>(choice.level), static_cast<float>(choice.next), choice.weight, 0.0f}}; });
    }

} // Lens::Internal

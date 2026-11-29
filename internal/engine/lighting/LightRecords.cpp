#include "engine/lighting/LightRecords.hpp"

#include <algorithm>
#include <cmath>

namespace Lens::Internal {

    namespace {

        constexpr const char* lightsOwner = "lighting";

        Topic* makeTopic(Telemetry& core, const char* name, SignalKind kind, TelemetryMode level, const char* label, const char* unit = "")
        {
            return &core.topics().add({name, kind, lightsOwner, level, false, std::nullopt, unit, label});
        }

        bool isSpot(const LightCandidate& candidate)
        {
            return candidate.light.spot.w != noCone;
        }

    } // namespace

    LightTopics registerLightTopics(Telemetry& core)
    {
        LightTopics topics;
        topics.kept = makeTopic(core, "lights.kept", SignalKind::Record, TelemetryMode::Watch, "Lights kept");
        topics.dropped = makeTopic(core, "lights.dropped", SignalKind::Record, TelemetryMode::Deep, "Lights dropped");
        topics.candidates = makeTopic(core, "lights.candidates", SignalKind::Metric, TelemetryMode::Watch, "Lights in the scene");
        topics.keptCount = makeTopic(core, "lights.keptCount", SignalKind::Metric, TelemetryMode::Watch, "Lights kept (count)");
        topics.keptImportanceMin = makeTopic(core, "lights.keptImportanceMin", SignalKind::Metric, TelemetryMode::Watch, "Least important kept light");
        topics.droppedImportanceMax = makeTopic(core, "lights.droppedImportanceMax", SignalKind::Metric, TelemetryMode::Watch, "Most important dropped light");
        topics.tileMostWanted = makeTopic(core, "lights.tileMostWanted", SignalKind::Metric, TelemetryMode::Watch, "Most lights reaching one tile");
        return topics;
    }

    void recordLightSelection(const LightTopics& topics, std::span<const LightCandidate> candidates, size_t keptCount)
    {
        keptCount = std::min(keptCount, candidates.size());
        LENS_METRIC(*topics.candidates, static_cast<double>(candidates.size()));
        LENS_METRIC(*topics.keptCount, static_cast<double>(keptCount));
        if (topics.keptImportanceMin->on() || topics.droppedImportanceMax->on()) {
            float least = keptCount > 0 ? candidates[0].importance : 0.0f;
            for (size_t i = 0; i < keptCount; ++i) least = std::min(least, candidates[i].importance);
            // gatherLights partitions the list so that the most important of the lights left out is the first of them: no pass over the rest, however many lights the scene has.
            const float most = keptCount < candidates.size() ? candidates[keptCount].importance : 0.0f;
            LENS_METRIC(*topics.keptImportanceMin, static_cast<double>(least));
            LENS_METRIC(*topics.droppedImportanceMax, static_cast<double>(most));
        }
        if (topics.kept->on()) {
            for (size_t rank = 0; rank < keptCount; ++rank) {
                const LightCandidate& light = candidates[rank];
                LENS_RECORD(*topics.kept, [&] { return RecordFields{light.entity, {static_cast<float>(rank), isSpot(light) ? 1.0f : 0.0f, 0.0f, 0.0f}}; });
            }
        }
        if (topics.dropped->on()) {
            for (size_t i = keptCount; i < candidates.size(); ++i) {
                const LightCandidate& light = candidates[i];
                LENS_RECORD(*topics.dropped, [&] { return RecordFields{light.entity, {light.importance, std::sqrt(light.distanceSquared), 0.0f, 0.0f}}; });
            }
        }
    }

    void recordLightTiles(const LightTopics& topics, const LightTileStats& stats)
    {
        LENS_METRIC(*topics.tileMostWanted, static_cast<double>(stats.mostWanted));
    }

} // Lens::Internal

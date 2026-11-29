#pragma once

#include <cstddef>
#include <span>
#include "engine/lighting/LightTiles.hpp"
#include "engine/lighting/Lights.hpp"
#include "engine/telemetry/Telemetry.hpp"

namespace Lens::Internal {

    // What the engine tells about its choice of lights (the inspection protocol reads these: `trace.query`). The topics are made once; a topic that is Off costs the choice one branch.
    //   lights.kept (record, Watch)      the lights in the 128 that are drawn: the subject is the entity, `values` are {rank, is a spot light, 0, 0}, the rank being the place in the nearest-first
    //                                    order. It stores changes: a light that enters or leaves the set, or moves in the order, is one record.
    //   lights.dropped (record, Deep)    the lights that did not make it, with {importance, distance in metres, 0, 0} (the first 1024).
    //   lights.candidates, lights.keptCount, lights.keptImportanceMin, lights.droppedImportanceMax (metrics, Watch)
    //                                    how many lights there were, how many were kept, and how close to the cutoff the choice was: the least important kept and the most important dropped. None of them grows with the scene (the dropped one is the first of the lights left out; only lights.dropped, in Deep, goes through them all).
    //   lights.tileMostWanted (metric, Watch)
    //                                    the most lights that reach one tile of the picture: how many the busiest tile's loop in the shader goes through (a tile holds all of them: nothing is left out).
    struct LightTopics {
        Topic* kept{nullptr};
        Topic* dropped{nullptr};
        Topic* candidates{nullptr};
        Topic* keptCount{nullptr};
        Topic* keptImportanceMin{nullptr};
        Topic* droppedImportanceMax{nullptr};
        Topic* tileMostWanted{nullptr};
    };

    // Makes the topics in `core` (throws std::invalid_argument if the names are taken).
    [[nodiscard]] LightTopics registerLightTopics(Telemetry& core);

    // Tells what `gatherLights` chose: `candidates` is the list it worked in, whose first `keptCount` are the lights kept (nearest first) and the rest those dropped. Does nothing for a topic that is Off.
    void recordLightSelection(const LightTopics& topics, std::span<const LightCandidate> candidates, size_t keptCount);

    // Tells how busy the tiles were (see LightTileStats). Does nothing for a topic that is Off.
    void recordLightTiles(const LightTopics& topics, const LightTileStats& stats);

} // Lens::Internal

#pragma once

#include <cstdint>
#include "engine/geometry/LodSelection.hpp"
#include "engine/telemetry/Telemetry.hpp"

namespace Lens::Internal {

    // What the scene pass tells about its choices (the inspection protocol reads these: `trace.query`). Both are Deep, because they say something of every object:
    //   cull.drawn (record)   the things that were not left out because they are outside the view: the subject is the entity, nothing else. It stores only the entering and the leaving.
    //   lod.level (record)    the level of detail chosen for a thing: `values` are {level, next level, how much of the next one shows, 0}; it stores a change of level or of the fade.
    struct SceneTopics {
        Topic* cull{nullptr};
        Topic* lod{nullptr};
    };

    // Makes the topics in `core` (throws std::invalid_argument if the names are taken).
    [[nodiscard]] SceneTopics registerSceneTopics(Telemetry& core);

    // Tells that `entity` was kept in view, with the level of detail chosen for it. Does nothing for a topic that is Off.
    void recordSceneChoice(const SceneTopics& topics, uint32_t entity, const LodChoice& choice);

} // Lens::Internal

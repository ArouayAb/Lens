#pragma once

#include <cstdint>

namespace Lens::Internal {

    // What a pass of the frame drew: the draw calls and triangles it recorded, and how many entities it looked at and how many of them it drew.
    struct PassCount {
        uint32_t drawCalls{0};
        uint64_t triangles{0};
        uint32_t entitiesSeen{0};
        uint32_t entitiesDrawn{0};
    };

} // Lens::Internal

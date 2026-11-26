#pragma once

#include <cstdint>

namespace Collector {

    // The groups of colliders in Collector (bits, see Lens::Collider): what each thing is, and so what can touch what.
    namespace Layer {
        inline constexpr uint32_t player = 1;
        inline constexpr uint32_t wall = 2;
        inline constexpr uint32_t coin = 4;
        inline constexpr uint32_t hazard = 8;
        inline constexpr uint32_t crate = 16;
    } // namespace Layer

} // Collector

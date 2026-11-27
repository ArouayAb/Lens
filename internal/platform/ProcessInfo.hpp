#pragma once

#include <cstdint>

namespace Lens::Internal {

    // Memory the whole program uses, as the operating system counts it (resident memory), in bytes. 0 if unknown.
    [[nodiscard]] uint64_t processMemoryBytes();

    // CPU time the whole program has used since it started (user and system, all threads), in seconds.
    [[nodiscard]] double processCpuSeconds();

} // Lens::Internal

#pragma once

#include <cstddef>
#include <cstdint>

namespace Lens::Internal {

    // How much memory the engine asked for, counted. It exists to find out where a frame allocates, because a steady frame that allocates nothing is faster and does not hitch.
    //
    // Counting is a build option (LENS_COUNT_ALLOCATIONS; the `profile` preset turns it on): the library then has its own `operator new` and `operator delete` that count and call
    // malloc, and the physics library's allocator counts too. The library's symbols are hidden, so this counts what the engine's own code allocates and takes over nothing in the
    // program that uses it. What it cannot see: memory the graphics driver, the sound library or the operating system allocate, and plain malloc calls. A build that does not count has no
    // replacement operators and nothing here costs anything: the totals stay 0.
    struct AllocationTotals {
        uint64_t allocations{0}; // calls
        uint64_t bytes{0};       // what they asked for (not what the allocator gave, and not what is still alive)
    };

    // Whether this build counts.
    [[nodiscard]] bool allocationsAreCounted();

    // Everything counted since the program started, by every thread. Reading it is cheap and does not stop anything.
    [[nodiscard]] AllocationTotals allocationTotals();

    // Counts one allocation of `bytes`. The replacement operators call it, and so does the physics library's allocator. Does nothing in a build that does not count.
    void noteAllocation(size_t bytes);

} // Lens::Internal

#pragma once

namespace Lens::Internal {

    // How many threads the machine can run at the same time (hardware threads, so a machine with hyper-threading counts each core twice), at least 1: the standard library may say 0 when it
    // does not know.
    [[nodiscard]] int hardwareThreads();

    // How many threads to use when the setting leaves it to the engine. Not always every thread the machine has: on a machine with fast and slow cores (Apple silicon) the slow ones make the
    // fast ones wait for them at the end of every step, and the physics got slower with them (on a 10 fast + 4 slow cores machine: 4.0 times faster with 10 threads and 3.3 with 14).
    // So it is the number of fast cores where the system says (macOS), and the number of hardware threads elsewhere. At least 1, at most hardwareThreads().
    [[nodiscard]] int defaultThreads();

    // The number of threads to use for a `performance.threads` setting: 0 is defaultThreads(), and any other number is that many, but never more than the machine has threads (more only take
    // turns), and never less than 1.
    [[nodiscard]] int resolveThreads(int wanted);

} // Lens::Internal

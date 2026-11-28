#pragma once

#include <cstdint>

// Numbers about what the engine is doing, for finding out why a game is slow or large. Read them from
// Engine::stats(); the engine can also draw them over the game (DeveloperSettings::overlay).
// Times are in milliseconds.

namespace Lens {

    struct FrameTimeStats {
        double latest = 0.0;      // the last frame, from the start of one frame to the start of the next
        double average = 0.0;     // over the last 120 frames
        double minimum = 0.0;
        double maximum = 0.0;
        double onePercentLow = 0.0; // the slowest 1% of frames were at least this slow (99th percentile)
    };

    // Where the CPU spent the last frame.
    struct StageTimes {
        double events = 0.0;   // window events and input
        double entities = 0.0; // the hooks of every entity (onStart, onUpdate)
        double acquire = 0.0;  // waiting for the GPU to finish an older frame and for a free image
        double record = 0.0;   // preparing and recording the drawing commands
        double present = 0.0;  // submitting and showing the frame (this is where vsync waits)
    };

    // How long the GPU spent on one named part of the last finished frame ("Frame" is all of it, the others are parts of it).
    struct GpuPassTime {
        char name[24] = {};
        double milliseconds = 0.0;
    };
    inline constexpr int maxGpuPasses = 10;

    // What one pass of the frame drew (see EngineStats::passes). "Shadows", "Scene" and "Tone mapping" are counted; the overlay and the canvas are not.
    struct PassStats {
        char name[24] = {};
        uint32_t drawCalls = 0;
        uint64_t triangles = 0;
        uint32_t entitiesSeen = 0;  // the entities with a mesh that the pass looked at
        uint32_t entitiesDrawn = 0; // of them, the ones it drew (the others were left out: not visible, or not wanted by the pass)
    };
    inline constexpr int maxPassStats = 8;

    struct MemoryStats {
        uint64_t gpuUsed = 0;      // memory allocated by the engine's buffers and textures
        uint64_t gpuBudget = 0;    // what the driver gives the game (0 if unknown)
        uint64_t meshBytes = 0;    // of the above: vertex and index buffers
        uint64_t textureBytes = 0; // of the above: textures, with their mip levels
        uint64_t process = 0;      // memory of the whole program as the operating system counts it
    };

    // The rigid-body simulation in the last frame (see RigidBody). Without rigid bodies everything is 0.
    struct PhysicsStats {
        uint32_t bodies = 0;      // rigid bodies in the simulation
        uint32_t awakeBodies = 0; // of them, the ones that are moving or were pushed (the others sleep and cost almost nothing)
        uint32_t steps = 0;       // fixed steps run in the frame (0 when the frame was shorter than a step, more than 1 after a long frame)
        double stepMs = 0.0;      // the time all of those steps took together
        uint32_t threads = 1;     // the threads the simulation used (settings().performance.threads, as the machine allows)
    };

    // What the engine allocated in the last frame, when this build of Lens counts (it is a build option; `counted` says). A steady frame that allocates nothing is the aim. It counts
    // what the engine's own code allocates and what the physics library does; not the graphics driver, the sound library or plain malloc.
    struct AllocationStats {
        bool counted = false;      // false: this build does not count, and the numbers below are 0
        uint64_t allocations = 0;  // calls, between the start of the frame and its end
        uint64_t bytes = 0;        // what they asked for
    };

    struct EngineStats {
        uint64_t frame = 0;          // frames completed
        double fps = 0.0;            // 1000 / average frame time
        FrameTimeStats frameTime;
        StageTimes stages;
        // GPU time per part of a frame, in the order the parts began (the first is "Frame": all of it). It is measured by the GPU and read
        // back a couple of frames later, so it describes a frame a little older than the CPU numbers. gpuPassCount is 0 when this
        // GPU cannot take timestamps.
        uint32_t gpuPassCount = 0;
        GpuPassTime gpuPasses[maxGpuPasses];
        uint32_t drawCalls = 0;      // in the last frame, by the Scene pass: what the camera sees (the other passes are in `passes`)
        uint64_t triangles = 0;      // in the last frame, by the Scene pass
        uint32_t passCount = 0;      // how many of `passes` are filled in, in the order the passes ran
        PassStats passes[maxPassStats];
        uint32_t entities = 0;
        uint32_t meshes = 0;
        uint32_t materials = 0;
        MemoryStats memory;
        PhysicsStats physics;
        AllocationStats allocations;
        double cpuLoad = 0.0;        // CPU time of the program per second of real time: 1.0 = one core fully busy
    };

} // Lens

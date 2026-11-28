#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Bench {

    // What one scene measured.
    struct SceneResult {
        std::string name;
        std::string metric;         // what the score is made from: "frame ms", "physics step ms", ...
        float loadScale{1.0f};      // the load it was run at (1: the reference; the score only means something then)
        double measured{0.0};       // the number of that metric, the smaller the better
        double reference{0.0};      // what the reference run measured (0: this is not calibrated yet, no score)
        double score{0.0};
        double weight{1.0};
        uint32_t frames{0};
        double seconds{0.0};        // real time the scene took
        double averageFrameMs{0.0};
        double onePercentLowFps{0.0};
        double averageGpuMs{0.0};
        double averagePhysicsStepMs{0.0};
        uint32_t peakBodies{0};
        uint64_t drawCalls{0};      // of an average frame
        uint64_t triangles{0};
        uint64_t peakMemoryBytes{0};
        uint64_t peakGpuBytes{0};
        uint64_t peakTextureBytes{0};
        uint64_t peakMeshBytes{0};
        double buildSeconds{0.0};   // the time the world took to make: loading the files, making the entities
    };

    // What the run was: the machine and the choices, so that a result can be told from another.
    struct RunInfo {
        std::string gpu;
        std::string backend;
        std::string preset;
        std::string windowMode;
        std::string resolution;
        int pixelsWide{0};          // what the picture really was (a screen that cannot show the resolution says so here)
        int pixelsHigh{0};
        unsigned threads{0};
        std::string engineVersion;
        bool quick{false};          // a short run: no score
        double overall{0.0};
    };

    // The run as JSON (one object, with the scenes in a list), or as a table for the console.
    [[nodiscard]] std::string toJson(const RunInfo& run, const std::vector<SceneResult>& scenes);
    [[nodiscard]] std::string toTable(const RunInfo& run, const std::vector<SceneResult>& scenes);

} // Bench

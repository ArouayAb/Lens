#pragma once

#include <array>
#include <lens/profiling/Stats.hpp>
#include <vector>
#include "rhi/RenderTarget.hpp"

namespace Lens::Internal {

    // Collects the numbers of Engine::stats(). It only does arithmetic on what it is given (times in milliseconds, counts,
    // memory sizes), so every statistic can be tested with plain numbers. The engine measures; this keeps the
    // history and computes average, minimum, maximum and the slowest 1%.
    class StatsCollector {
    public:
        static constexpr size_t historySize = 120;

        // A frame took `milliseconds` (from the start of the previous frame to the start of this one).
        void addFrameTime(double milliseconds);

        // The CPU time of the last frame by stage, and what it drew.
        void setStages(const StageTimes& stages) { stats_.stages = stages; }
        void setDrawn(uint32_t drawCalls, uint64_t triangles)
        {
            stats_.drawCalls = drawCalls;
            stats_.triangles = triangles;
        }
        // What each pass drew (the first maxPassStats are kept; names are cut to fit).
        void setPasses(const PassStats* passes, size_t count);
        void setCounts(uint32_t entities, uint32_t meshes, uint32_t materials)
        {
            stats_.entities = entities;
            stats_.meshes = meshes;
            stats_.materials = materials;
        }
        // The GPU's timings of the last finished frame (the first maxGpuPasses are kept; names are cut to fit).
        void setGpuPasses(const std::vector<Rhi::GpuTiming>& timings);
        void setMemory(const MemoryStats& memory) { stats_.memory = memory; }
        void setPhysics(const PhysicsStats& physics) { stats_.physics = physics; }
        void setAllocations(const AllocationStats& allocations) { stats_.allocations = allocations; }
        void setCpuLoad(double cores) { stats_.cpuLoad = cores; }

        // A frame is complete.
        void frameFinished() { ++stats_.frame; }

        // The recent frame times, oldest first, in milliseconds (at most historySize of them), for drawing a graph.
        [[nodiscard]] size_t historyCount() const { return count_; }
        [[nodiscard]] double historyAt(size_t index) const;

        [[nodiscard]] const EngineStats& stats() const { return stats_; }

    private:
        EngineStats stats_;
        std::array<double, historySize> history_{};
        std::array<double, historySize> sorted_{}; // the history put in order, to find the lows: kept here so that a frame does not make a list of its own
        size_t next_{0};  // where the next value goes
        size_t count_{0}; // how many values are valid
    };

} // Lens::Internal

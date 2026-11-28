#pragma once

#include <array>
#include <lens/profiling/Stats.hpp>
#include "engine/stats/StatTopics.hpp"
#include "engine/telemetry/FrameStore.hpp"

namespace Lens::Internal {

    // Assembles the numbers of Engine::stats() from the metrics of the telemetry core (StatTopics), and keeps the one thing a single frame cannot give: the window of the last frame times that the average, the
    // minimum, the maximum and the slowest 1% are found in. The engine measures and emits; this reads the signals back, so every statistic can be tested with plain numbers.
    class StatsCollector {
    public:
        static constexpr size_t historySize = 120;

        StatsCollector()
        {
            passSlot_.fill(unused);
            gpuSlot_.fill(unused);
        }

        // A frame took `milliseconds` (from the start of the previous frame to the start of this one).
        void addFrameTime(double milliseconds);

        // The passes and the GPU parts of a frame replace those of the frame before: call these before the frame's figures are read, so that none is left over. A frame in which none is read keeps none.
        void beginPasses();
        void beginGpuPasses();
        // Puts the signals of `frame` from index `first` on (the ones the statistics emitted) where they belong in the struct. Signals of other topics are ignored.
        void assemble(const StatTopics& topics, const FrameStore::FrameView& frame, size_t first);

        // A frame is complete.
        void frameFinished() { ++stats_.frame; }

        // The recent frame times, oldest first, in milliseconds (at most historySize of them), for drawing a graph.
        [[nodiscard]] size_t historyCount() const { return count_; }
        [[nodiscard]] double historyAt(size_t index) const;

        [[nodiscard]] const EngineStats& stats() const { return stats_; }

    private:
        static constexpr int unused = -1;

        void assemblePass(const StatTopics& topics, const StatRole& role, double value);
        void assembleGpuPass(const StatTopics& topics, const StatRole& role, double value);

        EngineStats stats_;
        std::array<double, historySize> history_{};
        std::array<double, historySize> sorted_{}; // the history put in order, to find the lows: kept here so that a frame does not make a list of its own
        size_t next_{0};  // where the next value goes
        size_t count_{0}; // how many values are valid
        std::array<int, StatTopics::maxSeries> passSlot_{};    // where each pass of the series is in stats_.passes this frame, or unused
        std::array<int, StatTopics::maxSeries> gpuSlot_{};
    };

} // Lens::Internal

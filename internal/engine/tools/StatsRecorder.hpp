#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include "engine/stats/MemoryBudgetWatch.hpp"
#include "engine/render/Renderer.hpp"
#include "engine/stats/StatTopics.hpp"
#include "engine/stats/StatsCollector.hpp"
#include "engine/telemetry/Telemetry.hpp"
#include "rhi/Device.hpp"
#include "rhi/RenderTarget.hpp"

namespace Lens::Internal {

    // What the engine knows at the end of a frame, to be turned into statistics.
    struct FrameFigures {
        RenderStats drawn;                            // what the renderer reports (CPU stages, draw calls and what each pass drew)
        const Rhi::RenderTarget* target{nullptr};     // where the GPU's timings come from; null without a window
        uint32_t entities{0};
        uint32_t meshes{0};
        uint32_t materials{0};
        uint64_t meshBytes{0};
        uint64_t textureBytes{0};
    };

    // Measures the engine for Engine::stats(): it takes the figures the frame produced (the times of the stages, what was drawn, the counts) and asks the driver and the operating system for memory and CPU load, which
    // is only done about once a second because it is slow. It emits what it measures as the metrics of the telemetry core (StatTopics) and has StatsCollector put them together again as the struct, so the numbers
    // live in one place, the core's store. It does not know whether the statistics are shown anywhere; the caller decides whether to record at all (the developer setting `collectStats`).
    //
    // The figures the callers measure before the frame is finished are held until frameFinished, because only then is it known whether they are wanted. Used alone (the tests) it has a core of its own and runs
    // a frame of it for each call that emits; in the engine the core's frame is the one the profiler runs, and the metrics join it.
    class StatsRecorder {
    public:
        explicit StatsRecorder(Rhi::Device& device);
        StatsRecorder(Rhi::Device& device, Telemetry& core);

        [[nodiscard]] const StatsCollector& collector() const { return collector_; }
        [[nodiscard]] const EngineStats& stats() const { return collector_.stats(); }

        // A frame took `milliseconds` from the start of the previous one.
        void addFrameTime(double milliseconds);
        // The CPU time of the first two stages of the frame (events, entities), measured by the caller.
        void setEventsTime(double milliseconds) { eventsMs_ = milliseconds; }
        void setEntitiesTime(double milliseconds) { entitiesMs_ = milliseconds; }
        // The rigid-body simulation of the frame, measured by the caller (the steps are run by the frame, not by the renderer).
        void setPhysics(const PhysicsStats& physics) { physics_ = physics; }
        // What the frame allocated (see util/AllocationCounter.hpp), measured by the caller from the start of the frame to its end.
        void setAllocations(const AllocationStats& allocations) { allocations_ = allocations; }

        // The frame is complete. With `collect`, the figures are recorded; without, only the frame counter moves.
        void frameFinished(bool collect, const FrameFigures& figures);

    private:
        // Runs `body` (which emits) inside a core frame, and has the collector read what it emitted.
        template <class Body>
        void emitFrame(Body&& body);
        void emitFigures(const FrameFigures& figures);
        void emitPasses(const RenderStats& drawn);
        void emitGpuPasses(const Rhi::RenderTarget& target);
        void emitStaged();
        // Process memory, GPU memory and CPU load are asked from the operating system and the driver about once a second.
        void sampleSlowStats();

        Rhi::Device& device_;
        std::unique_ptr<Telemetry> ownedCore_; // first: made before core_ refers to it
        Telemetry& core_;
        StatTopics topics_;
        StatsCollector collector_;
        double eventsMs_{0.0};
        double entitiesMs_{0.0};
        PhysicsStats physics_;
        AllocationStats allocations_;
        MemoryBudgetWatch budgetWatch_;
        std::chrono::steady_clock::time_point lastSlowSample_{};
        double lastCpuSeconds_{0.0};
    };

} // Lens::Internal

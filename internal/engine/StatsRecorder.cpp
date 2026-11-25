#include "engine/StatsRecorder.hpp"
#include "util/Log.hpp"

#include "platform/ProcessInfo.hpp"

namespace Lens::Internal {

    void StatsRecorder::frameFinished(bool collect, const FrameFigures& figures)
    {
        LENS_LOG_BEGIN(trace, "StatsRecorder::frameFinished", collect, figures);
        if (collect) {
            stages_.acquire = figures.drawn.acquireMs;
            stages_.record = figures.drawn.recordMs;
            stages_.present = figures.drawn.presentMs;
            collector_.setStages(stages_);
            collector_.setDrawn(figures.drawn.drawCalls, figures.drawn.triangles);
            if (figures.target) collector_.setGpuPasses(figures.target->gpuTimings());
            collector_.setCounts(figures.entities, figures.meshes, figures.materials);
            sampleSlowStats();
            // What the assets use is known exactly and costs nothing to read, so it is always current.
            memory_.meshBytes = figures.meshBytes;
            memory_.textureBytes = figures.textureBytes;
            collector_.setMemory(memory_);
        }
        collector_.frameFinished();
        LENS_LOG_END(trace, "StatsRecorder::frameFinished");
    }

    void StatsRecorder::sampleSlowStats()
    {
        LENS_LOG_BEGIN(trace, "StatsRecorder::sampleSlowStats");
        const auto now = std::chrono::steady_clock::now();
        const bool first = lastSlowSample_ == std::chrono::steady_clock::time_point{};
        const double wallSeconds = std::chrono::duration<double>(now - lastSlowSample_).count();
        if (!first && wallSeconds < 1.0) {
            LENS_RETURN_VOID(trace, "StatsRecorder::sampleSlowStats");
        }

        const Rhi::MemoryUsage usage = device_.memoryUsage();
        memory_.gpuUsed = usage.used;
        memory_.gpuBudget = usage.budget;
        memory_.process = processMemoryBytes();

        const double cpuSeconds = processCpuSeconds();
        collector_.setCpuLoad(first ? 0.0 : (cpuSeconds - lastCpuSeconds_) / wallSeconds);
        lastCpuSeconds_ = cpuSeconds;
        lastSlowSample_ = now;
        LENS_LOG_END(trace, "StatsRecorder::sampleSlowStats");
    }

} // Lens::Internal

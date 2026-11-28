#include "engine/tools/StatsRecorder.hpp"

#include <algorithm>
#include <cstring>
#include "platform/system/ProcessInfo.hpp"
#include "util/diagnostics/Log.hpp"

namespace Lens::Internal {

    void StatsRecorder::frameFinished(bool collect, const FrameFigures& figures)
    {
        if (collect) {
            stages_.acquire = figures.drawn.acquireMs;
            stages_.record = figures.drawn.recordMs;
            stages_.present = figures.drawn.presentMs;
            collector_.setStages(stages_);
            collector_.setDrawn(figures.drawn.drawCalls, figures.drawn.triangles);
            PassStats passes[RenderStats::maxPasses];
            for (size_t i = 0; i < figures.drawn.passCount; ++i) {
                const RenderStats::Pass& pass = figures.drawn.passes[i];
                const size_t length = std::min(std::strlen(pass.name), sizeof(passes[i].name) - 1);
                std::copy_n(pass.name, length, passes[i].name);
                passes[i].drawCalls = pass.count.drawCalls;
                passes[i].triangles = pass.count.triangles;
                passes[i].entitiesSeen = pass.count.entitiesSeen;
                passes[i].entitiesDrawn = pass.count.entitiesDrawn;
            }
            collector_.setPasses(passes, figures.drawn.passCount);
            if (figures.target) collector_.setGpuPasses(figures.target->gpuTimings());
            collector_.setPhysics(physics_);
            collector_.setAllocations(allocations_);
            collector_.setCounts(figures.entities, figures.meshes, figures.materials);
            sampleSlowStats();
            // What the assets use is known exactly and costs nothing to read, so it is always current.
            memory_.meshBytes = figures.meshBytes;
            memory_.textureBytes = figures.textureBytes;
            collector_.setMemory(memory_);
        }
        collector_.frameFinished();
    }

    void StatsRecorder::sampleSlowStats()
    {
        const auto now = std::chrono::steady_clock::now();
        const bool first = lastSlowSample_ == std::chrono::steady_clock::time_point{};
        const double wallSeconds = std::chrono::duration<double>(now - lastSlowSample_).count();
        if (!first && wallSeconds < 1.0) {
            return;
        }

        const Rhi::MemoryUsage usage = device_.memoryUsage();
        memory_.gpuUsed = usage.used;
        memory_.gpuBudget = usage.budget;
        if (budgetWatch_.update(usage.used, usage.budget)) {
            LENS_LOG(warn, "GPU memory is at {:.0f}% of what the driver gives the game ({} of {} MB): textures and meshes may not fit (see graphics.textureMipSkip, and compressed textures in docs/assets.md)",
                     100.0 * static_cast<double>(usage.used) / static_cast<double>(usage.budget), usage.used >> 20, usage.budget >> 20);
        }
        memory_.process = processMemoryBytes();

        const double cpuSeconds = processCpuSeconds();
        collector_.setCpuLoad(first ? 0.0 : (cpuSeconds - lastCpuSeconds_) / wallSeconds);
        lastCpuSeconds_ = cpuSeconds;
        lastSlowSample_ = now;
    }

} // Lens::Internal

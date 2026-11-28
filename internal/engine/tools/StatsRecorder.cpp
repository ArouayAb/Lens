#include "engine/tools/StatsRecorder.hpp"

#include "platform/system/ProcessInfo.hpp"
#include "util/diagnostics/Log.hpp"

namespace Lens::Internal {

    namespace {

        // The core of a recorder used alone: room for the figures of a frame and a couple of frames.
        constexpr size_t ownCoreSignals = 512;
        constexpr size_t ownCoreFrames = 2;

        TelemetryLimits ownCoreLimits()
        {
            TelemetryLimits limits;
            limits.storeBytes = ownCoreSignals * sizeof(Signal);
            limits.storedFrames = ownCoreFrames;
            return limits;
        }

    } // namespace

    StatsRecorder::StatsRecorder(Rhi::Device& device) :
        device_(device), ownedCore_(std::make_unique<Telemetry>(ownCoreLimits())), core_(*ownedCore_), topics_(core_) {}

    StatsRecorder::StatsRecorder(Rhi::Device& device, Telemetry& core) : device_(device), core_(core), topics_(core_) {}

    template <class Body>
    void StatsRecorder::emitFrame(Body&& body)
    {
        const bool ownFrame = !core_.store().inFrame();
        if (ownFrame) core_.beginFrame(collector_.stats().frame);
        const size_t first = core_.store().currentFrame().size(); // what the profiler or anything else wrote before is not ours
        body();
        collector_.assemble(topics_, core_.store().currentFrame(), first);
        if (ownFrame) core_.endFrame();
    }

    void StatsRecorder::addFrameTime(double milliseconds)
    {
        emitFrame([&] { topics_.frameTime(milliseconds); });
    }

    void StatsRecorder::frameFinished(bool collect, const FrameFigures& figures)
    {
        if (collect) {
            collector_.beginPasses();
            if (figures.target) collector_.beginGpuPasses();
            emitFrame([&] { emitFigures(figures); });
        }
        collector_.frameFinished();
    }

    void StatsRecorder::emitFigures(const FrameFigures& figures)
    {
        emitStaged();
        topics_.emit(Stat::StageAcquire, figures.drawn.acquireMs);
        topics_.emit(Stat::StageRecord, figures.drawn.recordMs);
        topics_.emit(Stat::StagePresent, figures.drawn.presentMs);
        topics_.emit(Stat::DrawCalls, figures.drawn.drawCalls);
        topics_.emit(Stat::Triangles, static_cast<double>(figures.drawn.triangles));
        emitPasses(figures.drawn);
        if (figures.target) emitGpuPasses(*figures.target);
        topics_.emit(Stat::Entities, figures.entities);
        topics_.emit(Stat::Meshes, figures.meshes);
        topics_.emit(Stat::Materials, figures.materials);
        sampleSlowStats();
        // What the assets use is known exactly and costs nothing to read, so it is always current.
        topics_.emit(Stat::MeshBytes, static_cast<double>(figures.meshBytes));
        topics_.emit(Stat::TextureBytes, static_cast<double>(figures.textureBytes));
    }

    // The figures the callers measured before the frame was finished.
    void StatsRecorder::emitStaged()
    {
        topics_.emit(Stat::StageEvents, eventsMs_);
        topics_.emit(Stat::StageEntities, entitiesMs_);
        topics_.emit(Stat::PhysicsBodies, physics_.bodies);
        topics_.emit(Stat::PhysicsAwake, physics_.awakeBodies);
        topics_.emit(Stat::PhysicsSteps, physics_.steps);
        topics_.emit(Stat::PhysicsStepMs, physics_.stepMs);
        topics_.emit(Stat::PhysicsThreads, physics_.threads);
        topics_.emit(Stat::AllocationsCounted, allocations_.counted ? 1.0 : 0.0);
        topics_.emit(Stat::Allocations, static_cast<double>(allocations_.allocations));
        topics_.emit(Stat::AllocatedBytes, static_cast<double>(allocations_.bytes));
    }

    void StatsRecorder::emitPasses(const RenderStats& drawn)
    {
        for (size_t i = 0; i < drawn.passCount; ++i) {
            const RenderStats::Pass& pass = drawn.passes[i];
            topics_.pass(pass.name, pass.count.drawCalls, pass.count.triangles, pass.count.entitiesSeen, pass.count.entitiesDrawn);
        }
    }

    void StatsRecorder::emitGpuPasses(const Rhi::RenderTarget& target)
    {
        for (const Rhi::GpuTiming& timing : target.gpuTimings()) topics_.gpuPass(timing.name.c_str(), timing.milliseconds);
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
        topics_.emit(Stat::GpuUsed, static_cast<double>(usage.used));
        topics_.emit(Stat::GpuBudget, static_cast<double>(usage.budget));
        if (budgetWatch_.update(usage.used, usage.budget)) {
            LENS_LOG(warn, "GPU memory is at {:.0f}% of what the driver gives the game ({} of {} MB): textures and meshes may not fit (see graphics.textureMipSkip, and compressed textures in docs/assets.md)",
                     100.0 * static_cast<double>(usage.used) / static_cast<double>(usage.budget), usage.used >> 20, usage.budget >> 20);
        }
        topics_.emit(Stat::ProcessBytes, static_cast<double>(processMemoryBytes()));

        const double cpuSeconds = processCpuSeconds();
        topics_.emit(Stat::CpuLoad, first ? 0.0 : (cpuSeconds - lastCpuSeconds_) / wallSeconds);
        lastCpuSeconds_ = cpuSeconds;
        lastSlowSample_ = now;
    }

} // Lens::Internal

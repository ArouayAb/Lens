#include "engine/profiling/RunRecorder.hpp"

#include <algorithm>

namespace Lens::Internal {

    namespace {

        // What a recording takes room for at the start, so that the first frames do not grow the lists again and again.
        constexpr size_t firstReserveFrames = 1024;
        constexpr size_t firstReserveScopesPerFrame = 64;

    } // namespace

    void RunRecorder::start(uint32_t warmupFrames)
    {
        frames_.clear();
        scopes_.clear();
        gpuPasses_.clear();
        peakMemory_ = {};
        warmupLeft_ = warmupFrames;
        warmupSkipped_ = 0;
        origin_ = {};
        recording_ = true;
        frames_.reserve(firstReserveFrames);
        scopes_.reserve(firstReserveFrames * firstReserveScopesPerFrame);
    }

    void RunRecorder::add(const FrameSample& sample, Clock::time_point frameStart, std::span<const ProfileScopeRecord> scopes, const EngineStats& stats)
    {
        if (!recording_) return;
        if (warmupLeft_ > 0) {
            --warmupLeft_;
            ++warmupSkipped_;
            return;
        }
        if (frames_.empty()) origin_ = frameStart;

        Frame frame;
        frame.sample = sample;
        frame.startMs = std::chrono::duration<double, std::milli>(frameStart - origin_).count();
        frame.firstScope = scopes_.size();
        frame.firstGpuPass = gpuPasses_.size();
        frame.gpuPassCount = std::min<uint32_t>(stats.gpuPassCount, maxGpuPasses);
        scopes_.insert(scopes_.end(), scopes.begin(), scopes.end());
        gpuPasses_.insert(gpuPasses_.end(), stats.gpuPasses, stats.gpuPasses + frame.gpuPassCount);
        frames_.push_back(frame);

        peakMemory_.gpuUsed = std::max(peakMemory_.gpuUsed, stats.memory.gpuUsed);
        peakMemory_.gpuBudget = std::max(peakMemory_.gpuBudget, stats.memory.gpuBudget);
        peakMemory_.meshBytes = std::max(peakMemory_.meshBytes, stats.memory.meshBytes);
        peakMemory_.textureBytes = std::max(peakMemory_.textureBytes, stats.memory.textureBytes);
        peakMemory_.process = std::max(peakMemory_.process, stats.memory.process);

        if (frames_.size() >= Profiler::maxRecordedFrames) recording_ = false;
    }

} // Lens::Internal

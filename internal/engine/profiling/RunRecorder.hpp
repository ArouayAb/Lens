#pragma once

#include <chrono>
#include <cstdint>
#include <lens/profiling/Profiler.hpp>
#include <lens/profiling/Stats.hpp>
#include <span>
#include <vector>

namespace Lens::Internal {

    // Every frame of a run, kept for saving (see Profiler::startRecording). It only stores what it is given, in the order it comes: the frame's sample, where
    // the frame began, its scopes and the GPU's times; and the largest memory use seen. Writing it out is ProfileExport's job.
    class RunRecorder {
    public:
        using Clock = std::chrono::steady_clock;

        // What was kept of one frame.
        struct Frame {
            FrameSample sample;
            double startMs{0.0};      // when the frame began, from the beginning of the first recorded frame
            size_t firstScope{0};     // its scopes are scopes_[firstScope, firstScope + sample.scopeCount)
            size_t firstGpuPass{0};
            uint32_t gpuPassCount{0};
        };

        // Starts a new recording (the old one is thrown away): the first `warmupFrames` frames given to add() are not kept.
        void start(uint32_t warmupFrames);
        void stop() { recording_ = false; }
        [[nodiscard]] bool recording() const { return recording_; }

        // A frame is complete. Does nothing unless recording. The recording stops by itself when it holds Profiler::maxRecordedFrames.
        void add(const FrameSample& sample, Clock::time_point frameStart, std::span<const ProfileScopeRecord> scopes, const EngineStats& stats);

        [[nodiscard]] size_t frameCount() const { return frames_.size(); }
        [[nodiscard]] const Frame& frame(size_t index) const { return frames_[index]; }
        [[nodiscard]] std::span<const ProfileScopeRecord> scopesOf(const Frame& frame) const { return {scopes_.data() + frame.firstScope, frame.sample.scopeCount}; }
        [[nodiscard]] std::span<const GpuPassTime> gpuPassesOf(const Frame& frame) const { return {gpuPasses_.data() + frame.firstGpuPass, frame.gpuPassCount}; }
        [[nodiscard]] uint32_t warmupSkipped() const { return warmupSkipped_; }
        [[nodiscard]] const MemoryStats& peakMemory() const { return peakMemory_; }

    private:
        bool recording_{false};
        uint32_t warmupLeft_{0};
        uint32_t warmupSkipped_{0};
        Clock::time_point origin_{};
        std::vector<Frame> frames_;
        std::vector<ProfileScopeRecord> scopes_;
        std::vector<GpuPassTime> gpuPasses_;
        MemoryStats peakMemory_; // each field is the largest seen
    };

} // Lens::Internal

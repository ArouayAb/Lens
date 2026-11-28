#pragma once

#include <chrono>
#include <functional>
#include <lens/profiling/Profiler.hpp>
#include <vector>
#include "engine/profiling/FrameHistory.hpp"
#include "engine/profiling/ProfileExport.hpp"
#include "engine/profiling/RunRecorder.hpp"
#include "util/threading/ThreadGuard.hpp"

namespace Lens::Internal {

    // The scoped timers behind Engine::profiler(), and the history of the frames with its hitches (FrameHistory). A frame is recorded into one list, and when the frame finishes that list becomes the one that can be read
    // and the other is emptied for the next frame, so a reader never sees a frame that is half done. Both lists are reserved once (Profiler::maxScopes), so a
    // steady frame allocates nothing. When it is off, begin() and end() return at once.
    //
    // Switching it on or off takes effect when the next frame starts, so a frame never holds half of a pair of begin and end.
    class ProfilerImpl final : public Profiler {
    public:
        ProfilerImpl();

        // What a saved run says about where it comes from (the engine's version, the GPU, the settings in force). Asked when saving.
        void setInfoProvider(std::function<ProfileRunInfo()> provider) { infoProvider_ = std::move(provider); }

        // How many frames the history keeps and what a hitch is (see DeveloperSettings::historyFrames and hitchMs). Cheap to call every frame.
        void configure(size_t historyFrames, double hitchMs);

        // A frame starts: `enabled` is whether it is recorded. Whatever the last frame left open is dropped.
        void startFrame(bool enabled);
        // The frame is complete: its scopes are what scopes() returns now. Scopes still open end here. The frame goes into the history with its time (from
        // startFrame to now) and the figures of `stats`, which are what the engine measured for this frame.
        void finishFrame(const EngineStats& stats = {});

        [[nodiscard]] bool enabled() const override { return enabled_; }
        void begin(const char* name) override;
        void end() override;
        [[nodiscard]] size_t scopeCount() const override { return finished_.size(); }
        [[nodiscard]] const ProfileScopeRecord* scopes() const override { return finished_.data(); }
        [[nodiscard]] uint32_t droppedScopes() const override { return finishedDropped_; }
        [[nodiscard]] size_t historyCount() const override { return history_.count(); }
        [[nodiscard]] const FrameSample& historyAt(size_t index) const override { return history_.at(index); }
        [[nodiscard]] double hitchThresholdMs() const override { return history_.hitchThresholdMs(); }
        [[nodiscard]] size_t hitchCount() const override { return history_.hitchCount(); }
        [[nodiscard]] const HitchCapture& hitchAt(size_t index) const override { return history_.hitch(index); }
        void startRecording(uint32_t warmupFrames) override;
        void stopRecording() override;
        [[nodiscard]] bool isRecording() const override { return run_.recording(); }
        [[nodiscard]] uint32_t recordedFrames() const override { return static_cast<uint32_t>(run_.frameCount()); }
        bool save(const char* directory) override;

    private:
        using Clock = std::chrono::steady_clock;
        [[nodiscard]] double millisecondsNow() const;

        bool enabled_{false};
        Clock::time_point frameStart_{};
        std::vector<ProfileScopeRecord> recording_; // the frame that is running
        std::vector<ProfileScopeRecord> finished_;  // the last frame that finished
        std::vector<size_t> open_;                  // the indexes in recording_ of the scopes that have begun and not ended, innermost last
        std::vector<uint64_t> allocationsAtBegin_;  // for each of them, the allocation count when it began
        uint32_t droppedInside_{0};                 // scopes that did not fit and are still open, so that their ends are matched
        uint32_t dropped_{0};                       // scopes of this frame that did not fit
        uint32_t finishedDropped_{0};
        FrameHistory history_;
        RunRecorder run_;
        std::function<ProfileRunInfo()> infoProvider_;
        ThreadGuard thread_; // the recording and saving are called from the engine's thread
    };

} // Lens::Internal

#pragma once

#include <array>
#include <deque>
#include <lens/profiling/Profiler.hpp>
#include <vector>
#include "engine/profiling/HitchDetector.hpp"

namespace Lens::Internal {

    // The memory of the profiler: a sample of each of the last frames, and, for the hitches, the scopes of the frames around the slow one.
    //
    // A sample is small (a few dozen bytes), so many are kept (a ring). The scopes of a frame are bigger and only matter for a frame that was slow, so the last
    // few frames keep their scopes in a small ring (Profiler::contextFrames of them), and when a frame turns out to be a hitch, those and the next few are copied
    // into a capture. A slow frame within the frames after a hitch joins that hitch's capture instead of making another.
    class FrameHistory {
    public:
        explicit FrameHistory(size_t capacity = 600) { setCapacity(capacity); }

        // How many samples are kept (at least 1). Smaller than before: the oldest samples go.
        void setCapacity(size_t frames);
        // The hitch threshold, in milliseconds; 0 for the automatic one (see HitchDetector).
        void setHitchThreshold(double milliseconds) { detector_.setThreshold(milliseconds); }

        // A frame is complete. `scopes` are its scopes (copied when they are needed). Fills in sample.scopeCount and sample.hitch, and returns the sample
        // as it was kept.
        FrameSample add(FrameSample sample, const ProfileScopeRecord* scopes, size_t scopeCount);

        // The samples, oldest first.
        [[nodiscard]] size_t count() const { return count_; }
        [[nodiscard]] const FrameSample& at(size_t index) const { return samples_[(first_ + index) % samples_.size()]; }

        // What the last frame was compared with to decide whether it was a hitch (0 before there is a threshold).
        [[nodiscard]] double hitchThresholdMs() const { return detector_.thresholdMs(); }

        // The hitches, oldest first (at most Profiler::maxHitches).
        [[nodiscard]] size_t hitchCount() const { return captures_.size(); }
        [[nodiscard]] const HitchCapture& hitch(size_t index) const { return captures_[index].view; }

    private:
        struct StoredFrame {
            FrameSample sample;
            std::vector<ProfileScopeRecord> scopes;
        };
        struct Capture {
            std::vector<StoredFrame> stored;
            std::vector<CapturedFrame> frames; // what a reader sees: the samples and pointers to the stored scopes
            HitchCapture view;
            size_t framesToWait{0};            // how many more frames join the capture
        };

        void join(Capture& capture, const StoredFrame& frame, bool hitch);
        void openCapture(size_t hitchSlot);
        static void refresh(Capture& capture);

        HitchDetector detector_;
        std::vector<FrameSample> samples_;
        size_t first_{0}; // the index of the oldest sample
        size_t count_{0};
        // The last frames with their scopes, the newest being the one just added: room for the frame and the contextFrames before it.
        std::array<StoredFrame, Profiler::contextFrames + 1> recent_{};
        size_t recentNext_{0};
        size_t recentCount_{0}; // how many of them hold a frame
        std::deque<Capture> captures_; // a deque: references to its elements stay valid while others are added at the back and removed at the front
    };

} // Lens::Internal

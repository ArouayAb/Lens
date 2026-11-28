#include "engine/profiling/FrameHistory.hpp"

#include <algorithm>

namespace Lens::Internal {

    void FrameHistory::setCapacity(size_t frames)
    {
        const size_t capacity = std::max<size_t>(frames, 1);
        if (capacity == samples_.size()) return;
        // The newest samples that fit are kept, oldest first, from the start of the new ring.
        std::vector<FrameSample> kept;
        kept.reserve(capacity);
        for (size_t i = count_ > capacity ? count_ - capacity : 0; i < count_; ++i) kept.push_back(at(i));
        count_ = kept.size();
        kept.resize(capacity);
        samples_ = std::move(kept);
        first_ = 0;
    }

    void FrameHistory::refresh(Capture& capture)
    {
        capture.frames.clear();
        for (const StoredFrame& frame : capture.stored) capture.frames.push_back({frame.sample, frame.scopes.data()});
        capture.view.frameCount = static_cast<uint32_t>(capture.frames.size());
        capture.view.frames = capture.frames.data();
    }

    void FrameHistory::openCapture(size_t hitchSlot)
    {
        Capture capture;
        // The frames before the slow one, oldest first: they are in the ring just before its slot.
        const size_t before = recentCount_ - 1;
        const size_t start = (hitchSlot + recent_.size() - before) % recent_.size();
        for (size_t i = 0; i < before; ++i) capture.stored.push_back(recent_[(start + i) % recent_.size()]);
        capture.view.hitchIndex = static_cast<uint32_t>(capture.stored.size());
        const StoredFrame& hitchFrame = recent_[hitchSlot];
        capture.stored.push_back(hitchFrame);
        capture.view.frame = hitchFrame.sample.frame;
        capture.view.frameMs = hitchFrame.sample.frameMs;
        capture.view.thresholdMs = detector_.thresholdMs();
        capture.framesToWait = Profiler::contextFrames;
        refresh(capture);

        captures_.push_back(std::move(capture));
        if (captures_.size() > Profiler::maxHitches) captures_.pop_front();
    }

    void FrameHistory::join(Capture& capture, const StoredFrame& frame, bool hitch)
    {
        capture.stored.push_back(frame);
        capture.framesToWait = hitch ? Profiler::contextFrames : capture.framesToWait - 1;
        refresh(capture);
    }

    FrameSample FrameHistory::add(FrameSample sample, const ProfileScopeRecord* scopes, size_t scopeCount)
    {
        sample.scopeCount = static_cast<uint32_t>(scopeCount);
        sample.hitch = detector_.check(sample.frameMs);

        if (count_ < samples_.size()) {
            samples_[(first_ + count_) % samples_.size()] = sample;
            ++count_;
        } else {
            samples_[first_] = sample;
            first_ = (first_ + 1) % samples_.size();
        }

        // The frame goes into the ring of recent frames (reusing the vector that was there), and from there into a capture if it belongs to one.
        StoredFrame& current = recent_[recentNext_];
        current.sample = sample;
        current.scopes.assign(scopes, scopes + scopeCount);
        const size_t slot = recentNext_;
        recentNext_ = (recentNext_ + 1) % recent_.size();
        recentCount_ = std::min(recentCount_ + 1, recent_.size());

        if (!captures_.empty() && captures_.back().framesToWait > 0) {
            join(captures_.back(), recent_[slot], sample.hitch);
        } else if (sample.hitch) {
            openCapture(slot);
        }
        return sample;
    }

} // Lens::Internal

#pragma once

#include <chrono>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "engine/telemetry/Signal.hpp"

namespace Lens::Internal {

    // The frames' signals as the store keeps them: one ring of fixed-size signals whose size is set once, from a byte cap, and a table of the frames in it. Nothing is allocated after the constructor, so a
    // signal on the hot path is a copy of 48 bytes. When the ring is full the oldest signals are overwritten, and a frame that lost any of its signals is dropped from the table whole: a reader never sees a
    // frame with a hole at its start. A frame that has more signals than the ring holds drops the extra ones (counted in droppedSignals()).
    //
    // Written and read on the engine's thread only. A reader looks between frames (a sink, at the end of one).
    class FrameStore {
    public:
        // The smallest ring that makes sense, so that a cap that is too small is refused and not silently useless.
        static constexpr size_t minimumSignals = 16;

        // Where a span was begun, so that it can be ended. A token of an earlier frame, or of a signal that was dropped, ends nothing.
        struct SpanToken {
            uint64_t sequence{noSequence};
            uint64_t frame{0};
        };
        static constexpr uint64_t noSequence = ~uint64_t{0};

        // One finished frame: its signals in the order they were made, in at most two pieces (the ring wraps).
        class FrameView {
        public:
            FrameView(uint64_t frame, const Signal* first, size_t firstCount, const Signal* second, size_t secondCount) :
                frame_(frame), first_(first), firstCount_(firstCount), second_(second), secondCount_(secondCount) {}

            [[nodiscard]] uint64_t frame() const { return frame_; }
            [[nodiscard]] size_t size() const { return firstCount_ + secondCount_; }
            [[nodiscard]] const Signal& operator[](size_t index) const { return index < firstCount_ ? first_[index] : second_[index - firstCount_]; }

        private:
            uint64_t frame_;
            const Signal* first_;
            size_t firstCount_;
            const Signal* second_;
            size_t secondCount_;
        };

        // `byteCap` is what the ring may use (at least minimumSignals signals); `maxFrames` is how many frames the table keeps (at least 1). Throws std::invalid_argument for a cap that is too small.
        FrameStore(size_t byteCap, size_t maxFrames);

        // --- Writing: a frame starts, signals are added, the frame ends ---
        void beginFrame(uint64_t frame);
        void endFrame();
        [[nodiscard]] bool inFrame() const { return inFrame_; }

        void addMetric(uint32_t topic, double value);
        void addRecord(uint32_t topic, RecordChange change, const RecordFields& fields);
        [[nodiscard]] SpanToken beginSpan(uint32_t topic);
        // `detail` is kept with the span (Signal::record.subject).
        void endSpan(const SpanToken& token, uint64_t detail = 0);
        // A span that was timed by someone else (a stretch of the frame that happened before the core's frame began, or on another clock): written already finished, at depth 0. Dropped like any signal when it does not fit.
        void addFinishedSpan(uint32_t topic, double startMs, double durationMs, uint64_t detail = 0);

        // --- What the store has done: the work counters (the method of #167 (overhead method) counts work, not only time) ---
        // The topics that are counted: the ids below this (the registry holds as many; a test of the registry checks they agree).
        static constexpr size_t maxTopicsCounted = 256;
        // Signals written for a topic since the store was made (dropped ones are not counted), and all of them.
        [[nodiscard]] uint64_t signalsOf(uint32_t topic) const { return topic < written_.size() ? written_[topic] : 0; }
        [[nodiscard]] uint64_t totalSignals() const { return nextSequence_; }
        // Signals in the frame that is running, and how much of the ring holds a signal (0 to 1): the room the cap leaves.
        [[nodiscard]] size_t signalsThisFrame() const { return inFrame_ ? static_cast<size_t>(nextSequence_ - frameBeginSequence_) : 0; }
        [[nodiscard]] double ringUsed() const { return static_cast<double>(std::min<uint64_t>(nextSequence_, ring_.size())) / static_cast<double>(ring_.size()); }

        // --- Reading: the finished frames, oldest first ---
        // The frame that is running, as far as it has got (empty when none is). Valid until the next signal is written.
        [[nodiscard]] FrameView currentFrame() const;
        [[nodiscard]] size_t frameCount() const { return tableCount_; }
        [[nodiscard]] FrameView frameAt(size_t index) const; // index must be less than frameCount()
        [[nodiscard]] size_t signalCapacity() const { return ring_.size(); }
        [[nodiscard]] size_t byteCapacity() const { return ring_.size() * sizeof(Signal); }
        // Signals that did not fit in their frame, or that came when no frame was running.
        [[nodiscard]] uint64_t droppedSignals() const { return dropped_; }

    private:
        struct FrameEntry {
            uint64_t frame{0};
            uint64_t beginSequence{0};
            uint64_t endSequence{0}; // one past the last signal
        };
        using Clock = std::chrono::steady_clock;

        [[nodiscard]] Signal* push(uint32_t topic, SignalKind kind); // null when the signal is dropped
        void evictOverwrittenFrames();
        [[nodiscard]] Signal& slot(uint64_t sequence) { return ring_[sequence % ring_.size()]; }
        [[nodiscard]] double millisecondsNow() const;
        [[nodiscard]] FrameView viewOf(uint64_t frame, uint64_t beginSequence, uint64_t endSequence) const;

        std::vector<Signal> ring_;
        std::vector<uint64_t> written_; // signals written for each topic, by id: reserved once, so counting allocates nothing
        std::vector<FrameEntry> table_;
        size_t tableHead_{0};  // the oldest frame
        size_t tableCount_{0};
        uint64_t nextSequence_{0};
        uint64_t frameBeginSequence_{0};
        uint64_t frameNumber_{0};
        uint16_t openSpans_{0};
        bool inFrame_{false};
        Clock::time_point frameStart_{};
        uint64_t dropped_{0};
    };

} // Lens::Internal

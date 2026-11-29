#include "engine/telemetry/FrameStore.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>

namespace Lens::Internal {

    FrameStore::FrameStore(size_t byteCap, size_t maxFrames)
    {
        const size_t signals = byteCap / sizeof(Signal);
        if (signals < minimumSignals) throw std::invalid_argument("FrameStore: a cap of " + std::to_string(byteCap) + " bytes holds fewer than " + std::to_string(minimumSignals) + " signals; give it more");
        if (maxFrames == 0) throw std::invalid_argument("FrameStore: it must keep at least one frame");
        ring_.resize(signals);
        written_.assign(maxTopicsCounted, 0);
        table_.resize(maxFrames);
    }

    double FrameStore::millisecondsNow() const
    {
        return std::chrono::duration<double, std::milli>(Clock::now() - frameStart_).count();
    }

    void FrameStore::beginFrame(uint64_t frame)
    {
        if (inFrame_) endFrame(); // a frame that was never ended is closed, so that the next one starts clean
        inFrame_ = true;
        frameNumber_ = frame;
        frameBeginSequence_ = nextSequence_;
        openSpans_ = 0;
        frameStart_ = Clock::now();
    }

    void FrameStore::endFrame()
    {
        if (!inFrame_) return;
        inFrame_ = false;
        const double now = millisecondsNow();
        if (openSpans_ > 0) { // a frame with no scope left open does not pay for a walk over its signals
            for (uint64_t sequence = frameBeginSequence_; sequence < nextSequence_; ++sequence) {
                Signal& signal = slot(sequence);
                if (signal.kind == SignalKind::Span && signal.second < 0.0) signal.second = now - signal.first; // a scope still open at the end of the frame ends here
            }
        }
        const size_t tail = (tableHead_ + tableCount_) % table_.size();
        table_[tail] = {frameNumber_, frameBeginSequence_, nextSequence_};
        if (tableCount_ == table_.size()) {
            tableHead_ = (tableHead_ + 1) % table_.size(); // the table is full: the oldest frame goes
        } else {
            ++tableCount_;
        }
    }

    Signal* FrameStore::push(uint32_t topic, SignalKind kind)
    {
        if (!inFrame_ || nextSequence_ - frameBeginSequence_ >= ring_.size()) {
            ++dropped_;
            return nullptr;
        }
        Signal& signal = slot(nextSequence_);
        ++nextSequence_;
        evictOverwrittenFrames();
        if (topic < written_.size()) ++written_[topic];
        signal = Signal{};
        signal.topic = topic;
        signal.kind = kind;
        return &signal;
    }

    // The signal just written took the place of the oldest one in the ring; a frame that began there is no longer whole.
    void FrameStore::evictOverwrittenFrames()
    {
        while (tableCount_ > 0 && nextSequence_ > ring_.size() && table_[tableHead_].beginSequence < nextSequence_ - ring_.size()) {
            tableHead_ = (tableHead_ + 1) % table_.size();
            --tableCount_;
        }
    }

    void FrameStore::addMetric(uint32_t topic, double value)
    {
        if (Signal* signal = push(topic, SignalKind::Metric)) signal->first = value;
    }

    void FrameStore::addRecord(uint32_t topic, RecordChange change, const RecordFields& fields)
    {
        if (Signal* signal = push(topic, SignalKind::Record)) {
            signal->change = change;
            signal->record = fields;
        }
    }

    void FrameStore::addFinishedSpan(uint32_t topic, double startMs, double durationMs, uint64_t detail)
    {
        if (Signal* signal = push(topic, SignalKind::Span)) {
            signal->first = startMs;
            signal->second = durationMs;
            signal->record.subject = detail;
        }
    }

    FrameStore::SpanToken FrameStore::beginSpan(uint32_t topic)
    {
        Signal* signal = push(topic, SignalKind::Span);
        if (signal == nullptr) return {};
        signal->first = millisecondsNow();
        signal->second = -1.0; // open: set when it ends, or when the frame does
        signal->depth = openSpans_;
        ++openSpans_;
        return {nextSequence_ - 1, frameNumber_};
    }

    void FrameStore::endSpan(const SpanToken& token, uint64_t detail)
    {
        const bool stillThere = inFrame_ && token.sequence != noSequence && token.frame == frameNumber_ && token.sequence >= frameBeginSequence_;
        if (!stillThere) return;
        Signal& signal = slot(token.sequence);
        signal.second = millisecondsNow() - signal.first;
        signal.record.subject = detail;
        if (openSpans_ > 0) --openSpans_;
    }

    FrameStore::FrameView FrameStore::viewOf(uint64_t frame, uint64_t beginSequence, uint64_t endSequence) const
    {
        const size_t count = static_cast<size_t>(endSequence - beginSequence);
        const size_t start = static_cast<size_t>(beginSequence % ring_.size());
        const size_t firstCount = std::min(count, ring_.size() - start);
        return {frame, ring_.data() + start, firstCount, ring_.data(), count - firstCount};
    }

    FrameStore::FrameView FrameStore::frameAt(size_t index) const
    {
        const FrameEntry& entry = table_[(tableHead_ + index) % table_.size()];
        return viewOf(entry.frame, entry.beginSequence, entry.endSequence);
    }

    FrameStore::FrameView FrameStore::currentFrame() const
    {
        return inFrame_ ? viewOf(frameNumber_, frameBeginSequence_, nextSequence_) : viewOf(frameNumber_, nextSequence_, nextSequence_);
    }

} // Lens::Internal

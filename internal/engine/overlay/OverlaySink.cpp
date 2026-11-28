#include "engine/overlay/OverlaySink.hpp"

namespace Lens::Internal {

    namespace {

        const TopicSample noSample{};

    } // namespace

    OverlaySink::OverlaySink(const TopicRegistry& registry) : registry_(registry)
    {
        samples_.reserve(TopicRegistry::maxTopics);
    }

    const TopicSample& OverlaySink::sampleOf(uint32_t topicId) const
    {
        return topicId < samples_.size() ? samples_[topicId] : noSample;
    }

    void OverlaySink::frameEnded(const FrameStore::FrameView& frame)
    {
        ++framesSeen_;
        if (samples_.size() < registry_.size()) samples_.resize(registry_.size()); // within the room reserved: no allocation
        // A topic's figure of this frame is made from all its signals in the frame: start them again when it first shows up in it.
        for (size_t i = 0; i < frame.size(); ++i) {
            const Signal& signal = frame[i];
            if (signal.topic >= samples_.size()) continue; // a topic made after this frame began
            TopicSample& sample = samples_[signal.topic];
            if (!sample.seen || sample.frame != frame.frame()) {
                sample = {true, frame.frame(), 0, 0.0};
            }
            ++sample.signals;
            switch (signal.kind) {
                case SignalKind::Metric: sample.value = signal.first; break;
                case SignalKind::Span: sample.value += signal.second; break;
                case SignalKind::Record: sample.value += 1.0; break;
            }
        }
    }

} // Lens::Internal

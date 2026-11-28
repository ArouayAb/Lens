#pragma once

#include <cstdint>
#include <vector>
#include "engine/telemetry/Telemetry.hpp"

namespace Lens::Internal {

    // What the overlay knows of one topic: its latest figure and when it was seen.
    struct TopicSample {
        bool seen{false};
        uint64_t frame{0};     // the frame it was last in
        uint32_t signals{0};   // how many signals it had in that frame
        double value{0.0};     // a metric: its last value; a span: the time of all its spans in the frame (ms); a record: how many changes it stored
    };

    // The overlay's page of topics reads this: a sink of the telemetry core that keeps the latest figure of every topic, so that a topic anyone registers is listed with no code for it. It is only added to the
    // core while the page is shown (the overlay hidden costs nothing: no sink, no call), and it allocates nothing in a steady frame (the room is reserved for as many topics as the registry holds).
    class OverlaySink final : public Sink {
    public:
        explicit OverlaySink(const TopicRegistry& registry);

        void frameEnded(const FrameStore::FrameView& frame) override;

        [[nodiscard]] const TopicRegistry& registry() const { return registry_; }
        // The sample of a topic by its id; empty (not seen) for a topic that has not been in a frame since the sink began.
        [[nodiscard]] const TopicSample& sampleOf(uint32_t topicId) const;
        [[nodiscard]] uint64_t framesSeen() const { return framesSeen_; }

    private:
        const TopicRegistry& registry_;
        std::vector<TopicSample> samples_; // by topic id
        uint64_t framesSeen_{0};
    };

} // Lens::Internal

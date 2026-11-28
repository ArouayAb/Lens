#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>
#include "engine/telemetry/FrameStore.hpp"
#include "engine/telemetry/TopicRegistry.hpp"
#include "util/threading/ThreadGuard.hpp"

namespace Lens::Internal {

    // Reads the signals of finished frames: the overlay, the history, the file export, the inspection protocol. Registered and removed at run time; called on the engine's thread.
    class Sink {
    public:
        virtual ~Sink() = default;
        // A frame has ended and these are its signals. The view is valid during the call only (the store reuses its memory): copy what you keep.
        virtual void frameEnded(const FrameStore::FrameView& frame) = 0;
    };

    // The sizes that are set up front. Nothing grows past them.
    struct TelemetryLimits {
        size_t storeBytes{4u << 20};     // the ring of signals
        size_t storedFrames{600};        // the frames the store remembers
        uint32_t snapshotEveryFrames{120}; // a record topic stores a full snapshot this often (and changes in between)
    };

    // The telemetry core (docs/telemetry.md): the topics, the mode they run at, the store of the last frames, and the sinks that read them. The engine calls beginFrame and endFrame once per frame; every signal is
    // emitted between the two, on the engine's thread, through the macros of Topic.hpp.
    //
    // A change of mode, a pin, an escalation or a new sink takes effect at the next beginFrame, so a frame is always made with one set of modes and a sink sees whole frames only.
    class Telemetry {
    public:
        static constexpr size_t maxSinks = 8;

        explicit Telemetry(const TelemetryLimits& limits = {});

        [[nodiscard]] TopicRegistry& topics() { return topics_; }
        [[nodiscard]] const TopicRegistry& topics() const { return topics_; }
        [[nodiscard]] const FrameStore& store() const { return store_; }

        // The engine's mode: the topics whose level it reaches run at it; the others are Off. Starts Off (nothing runs).
        void setMode(TelemetryMode mode);
        [[nodiscard]] TelemetryMode mode() const { return mode_; }
        // For the next `frames` frames the topics that escalate run at Deep, then they go back. Asking again while it runs starts the count again. Does nothing while the engine's mode is Off.
        void escalate(uint32_t frames);
        [[nodiscard]] uint32_t escalationFramesLeft() const { return escalationFrames_; }
        // Pins one topic's mode by hand (and lets go of it). False for a name that is not a topic.
        bool pinTopic(std::string_view name, TelemetryMode mode);
        bool unpinTopic(std::string_view name);

        void beginFrame(uint64_t frame);
        void endFrame();

        // A sink starts at the next frame (so it never sees half of one) and is gone at once when removed (it may be destroyed right after). Throws std::invalid_argument for one that is there already, and when
        // maxSinks are there.
        void addSink(Sink& sink);
        void removeSink(Sink& sink);
        [[nodiscard]] size_t sinkCount() const { return sinks_.size() + pendingSinks_.size(); }

    private:
        void applyChanges();
        void deliver();

        TelemetryLimits limits_;
        FrameStore store_;
        TopicRegistry topics_;
        TelemetryMode mode_{TelemetryMode::Off};
        uint32_t escalationFrames_{0};
        bool modesChanged_{false};
        bool delivering_{false};
        uint64_t frame_{0};
        std::vector<Sink*> sinks_;
        std::vector<Sink*> pendingSinks_;
        ThreadGuard thread_;
    };

} // Lens::Internal

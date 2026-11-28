#include "engine/telemetry/Telemetry.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>

namespace Lens::Internal {

    Telemetry::Telemetry(const TelemetryLimits& limits) :
        limits_(limits), store_(limits.storeBytes, limits.storedFrames), topics_(store_)
    {
        if (limits_.snapshotEveryFrames == 0) throw std::invalid_argument("Telemetry: snapshotEveryFrames must be at least 1");
        sinks_.reserve(maxSinks);
        pendingSinks_.reserve(maxSinks);
    }

    void Telemetry::setMode(TelemetryMode mode)
    {
        thread_.check("Telemetry::setMode");
        if (mode == mode_) return;
        mode_ = mode;
        modesChanged_ = true;
    }

    void Telemetry::escalate(uint32_t frames)
    {
        thread_.check("Telemetry::escalate");
        if (mode_ == TelemetryMode::Off || frames == 0) return;
        escalationFrames_ = frames;
        modesChanged_ = true;
    }

    bool Telemetry::pinTopic(std::string_view name, TelemetryMode mode)
    {
        thread_.check("Telemetry::pinTopic");
        modesChanged_ = true;
        return topics_.pin(name, mode);
    }

    bool Telemetry::unpinTopic(std::string_view name)
    {
        thread_.check("Telemetry::unpinTopic");
        modesChanged_ = true;
        return topics_.unpin(name);
    }

    void Telemetry::addSink(Sink& sink)
    {
        thread_.check("Telemetry::addSink");
        const auto isSink = [&](const Sink* other) { return other == &sink; };
        if (std::any_of(sinks_.begin(), sinks_.end(), isSink) || std::any_of(pendingSinks_.begin(), pendingSinks_.end(), isSink)) throw std::invalid_argument("Telemetry: this sink is already added");
        if (sinkCount() >= maxSinks) throw std::invalid_argument("Telemetry: there are already " + std::to_string(maxSinks) + " sinks");
        pendingSinks_.push_back(&sink);
    }

    void Telemetry::removeSink(Sink& sink)
    {
        thread_.check("Telemetry::removeSink");
        std::erase(pendingSinks_, &sink);
        if (delivering_) {
            std::replace(sinks_.begin(), sinks_.end(), &sink, static_cast<Sink*>(nullptr)); // a sink removes itself while it is being called: the list is cleaned when the delivery is over
        } else {
            std::erase(sinks_, &sink);
        }
    }

    // What was asked between frames takes effect now. An escalation of K frames is in force for K frames, and the modes go back at the start of the one after.
    void Telemetry::applyChanges()
    {
        if (modesChanged_) {
            topics_.applyModes(mode_, escalationFrames_ > 0);
            modesChanged_ = false;
        }
        if (escalationFrames_ > 0 && --escalationFrames_ == 0) modesChanged_ = true;
        sinks_.insert(sinks_.end(), pendingSinks_.begin(), pendingSinks_.end());
        pendingSinks_.clear();
    }

    void Telemetry::beginFrame(uint64_t frame)
    {
        thread_.check("Telemetry::beginFrame");
        frame_ = frame;
        applyChanges();
        store_.beginFrame(frame);
        topics_.beginRecords();
    }

    void Telemetry::endFrame()
    {
        thread_.check("Telemetry::endFrame");
        if (!store_.inFrame()) return;
        topics_.finishRecords(frame_ % limits_.snapshotEveryFrames == 0);
        store_.endFrame();
        deliver();
    }

    void Telemetry::deliver()
    {
        if (store_.frameCount() == 0 || sinks_.empty()) return;
        const FrameStore::FrameView view = store_.frameAt(store_.frameCount() - 1);
        delivering_ = true;
        for (size_t i = 0; i < sinks_.size(); ++i) {
            if (sinks_[i] != nullptr) sinks_[i]->frameEnded(view);
        }
        delivering_ = false;
        std::erase(sinks_, nullptr);
    }

} // Lens::Internal

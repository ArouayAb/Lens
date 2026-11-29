#pragma once

#include <cstddef>
#include <memory>
#include <string_view>
#include <vector>
#include "engine/telemetry/Topic.hpp"

namespace Lens::Internal {

    // The set of topics: the one source for what exists (the protocol's `describe`, the overlay's pages). Code adds a topic once, at start-up, and keeps the reference it gets; the set is open (a new topic needs no
    // change anywhere else). The registry also decides each topic's mode from the engine's mode, and runs the record trackers at the frame boundaries.
    class TopicRegistry {
    public:
        static constexpr size_t maxTopics = 256;
        static_assert(maxTopics == FrameStore::maxTopicsCounted, "the store counts the work of every topic the registry can hold");
        static constexpr size_t maxNameLength = 64;
        static constexpr size_t maxLabelLength = 64;
        static constexpr size_t maxUnitLength = 8;

        explicit TopicRegistry(FrameStore& store);

        // Adds a topic and returns it; the reference stays valid for the life of the registry. Throws std::invalid_argument, with the reason, for a name that is empty, too long, has a character that is not
        // printable ASCII or a space at either end, or is taken, for an empty owner, for a level of Off, and when maxTopics are there already.
        Topic& add(const TopicSpec& spec);

        [[nodiscard]] Topic* find(std::string_view name);
        [[nodiscard]] const Topic* find(std::string_view name) const;
        [[nodiscard]] size_t size() const { return topics_.size(); }
        [[nodiscard]] const Topic& at(size_t index) const { return *topics_[index]; } // in the order they were added

        // Chooses each topic's mode: a pinned topic has its pin; any other runs at `engine` when its level is not above it, and is Off otherwise; with `escalate`, the topics that escalate run at Deep (unless
        // pinned or the engine is Off). Called at a frame boundary only.
        void applyModes(TelemetryMode engine, bool escalate);

        // Pins a topic's mode by hand, or lets go of it. False for a name that is not a topic.
        bool pin(std::string_view name, TelemetryMode mode);
        bool unpin(std::string_view name);

        // The record topics that are on: their frame starts, and their changes (or a snapshot) are stored when it ends.
        void beginRecords();
        void finishRecords(bool snapshot);

    private:
        [[nodiscard]] static TelemetryMode modeFor(const Topic& topic, TelemetryMode engine, bool escalate);
        static void validate(const TopicSpec& spec);

        std::vector<std::unique_ptr<Topic>> topics_;
        FrameStore& store_;
    };

} // Lens::Internal

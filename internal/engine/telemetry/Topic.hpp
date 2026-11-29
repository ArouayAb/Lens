#pragma once

#include <cassert>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include "engine/telemetry/FrameStore.hpp"
#include "engine/telemetry/RecordTracker.hpp"

namespace Lens::Internal {

    // The units the overlay knows how to show (TopicSpec::unit): times in milliseconds and sizes in bytes. Any other unit is printed after the number as it is.
    inline constexpr const char* unitMilliseconds = "ms";
    inline constexpr const char* unitBytes = "B";

    // What code says to register a topic (see TopicRegistry::add).
    struct TopicSpec {
        std::string_view name;  // "lights.kept": printable ASCII (a profiler scope is "Canvas screen"); the same name is used by the inspection protocol
        SignalKind kind{SignalKind::Metric};
        std::string_view owner; // the part of the engine that emits it ("lighting")
        // The cheapest engine mode in which the topic runs (its cost class): Armed for a number that is free, Watch for what is cheap and does not grow with the scene, Deep for what costs what was asked for.
        TelemetryMode level{TelemetryMode::Watch};
        // Whether trouble (a hitch) turns this topic on at Deep for a while, so that the frames around it are explained.
        bool escalates{false};
        // A topic that is made already pinned has that mode from its first frame (a scope first seen in the middle of a frame is not lost).
        std::optional<TelemetryMode> pinned{};
        // How a value is shown ("ms", "B", "" for a plain number) and what it is called to a person (the name when empty).
        std::string_view unit{};
        std::string_view label{};
    };

    // One named stream of signals. Made by the registry (which owns it and never moves it), used through a reference by the code that emits. The mode changes only between frames, so a frame never has half a
    // scope or half a set of records; while the mode is Off, `on()` is the one branch the macros test and nothing else runs.
    class Topic {
    public:
        Topic(const Topic&) = delete;
        Topic& operator=(const Topic&) = delete;

        [[nodiscard]] bool on() const noexcept { return mode_ != TelemetryMode::Off; }
        [[nodiscard]] TelemetryMode mode() const noexcept { return mode_; }
        [[nodiscard]] bool deep() const noexcept { return mode_ == TelemetryMode::Deep; }
        // The mode someone set by hand (the protocol, a setting), or none when the engine's own mode decides.
        [[nodiscard]] std::optional<TelemetryMode> pin() const noexcept { return pin_; }

        [[nodiscard]] uint32_t id() const noexcept { return id_; }
        [[nodiscard]] const std::string& name() const noexcept { return name_; }
        [[nodiscard]] const std::string& owner() const noexcept { return owner_; }
        [[nodiscard]] SignalKind kind() const noexcept { return kind_; }
        [[nodiscard]] TelemetryMode level() const noexcept { return level_; }
        [[nodiscard]] bool escalates() const noexcept { return escalates_; }
        // The work of the topic: signals written since the start, and what they took in the store.
        [[nodiscard]] uint64_t signals() const { return store_->signalsOf(id_); }
        [[nodiscard]] uint64_t bytes() const { return signals() * sizeof(Signal); }
        [[nodiscard]] const std::string& unit() const noexcept { return unit_; }
        [[nodiscard]] const std::string& label() const noexcept { return label_; }

        // The emitters. Callers test on() first (the macros do); each is for one kind of topic.
        void metric(double value)
        {
            assert(kind_ == SignalKind::Metric);
            store_->addMetric(id_, value);
        }
        void record(const RecordFields& fields)
        {
            assert(kind_ == SignalKind::Record);
            tracker_->observe(fields);
        }
        [[nodiscard]] FrameStore::SpanToken beginSpan()
        {
            assert(kind_ == SignalKind::Span);
            return store_->beginSpan(id_);
        }
        void endSpan(const FrameStore::SpanToken& token, uint64_t detail = 0) { store_->endSpan(token, detail); }
        void addSpan(double startMs, double durationMs, uint64_t detail = 0)
        {
            assert(kind_ == SignalKind::Span);
            store_->addFinishedSpan(id_, startMs, durationMs, detail);
        }

    private:
        friend class TopicRegistry;
        Topic(uint32_t id, const TopicSpec& spec, FrameStore& store);

        uint32_t id_;
        std::string name_;
        std::string owner_;
        std::string unit_;
        std::string label_;
        SignalKind kind_;
        TelemetryMode level_;
        bool escalates_;
        TelemetryMode mode_;
        std::optional<TelemetryMode> pin_; // set by hand (the protocol, a setting): the engine's mode no longer decides this topic
        FrameStore* store_;
        std::unique_ptr<RecordTracker> tracker_; // record topics only
    };

    // Times the block it is in on a span topic: begins when it is made and ends when it goes away. While the topic is Off it does nothing.
    class SpanScope {
    public:
        explicit SpanScope(Topic& topic) : topic_(topic.on() ? &topic : nullptr)
        {
            if (topic_ != nullptr) token_ = topic_->beginSpan();
        }
        ~SpanScope()
        {
            if (topic_ != nullptr) topic_->endSpan(token_);
        }
        SpanScope(const SpanScope&) = delete;
        SpanScope& operator=(const SpanScope&) = delete;

    private:
        Topic* topic_; // null when nothing was begun, so the end matches
        FrameStore::SpanToken token_{};
    };

} // Lens::Internal

#define LENS_TELEMETRY_JOIN_(a, b) a##b
#define LENS_TELEMETRY_NAME_(a, b) LENS_TELEMETRY_JOIN_(a, b)
// Times the rest of the block on a span topic: LENS_SPAN(topic).
#define LENS_SPAN(topic) ::Lens::Internal::SpanScope LENS_TELEMETRY_NAME_(lensSpan_, __LINE__)(topic)
// One number for the frame on a metric topic. The value is worked out only when the topic is on: LENS_METRIC(topic, expensiveCount()).
#define LENS_METRIC(topic, value)                                          \
    do {                                                                   \
        ::Lens::Internal::Topic& lensMetricTopic_ = (topic);               \
        if (lensMetricTopic_.on()) lensMetricTopic_.metric(value);         \
    } while (false)
// One subject kept this frame on a record topic: LENS_RECORD(topic, lambda). The lambda (the rest of the arguments, so commas inside it are fine) returns the RecordFields; it runs only when the topic is on, so what it costs is paid only then.
#define LENS_RECORD(topic, ...)                                            \
    do {                                                                   \
        ::Lens::Internal::Topic& lensRecordTopic_ = (topic);               \
        if (lensRecordTopic_.on()) lensRecordTopic_.record((__VA_ARGS__)()); \
    } while (false)

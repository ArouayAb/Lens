#include "engine/telemetry/TopicRegistry.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>

namespace Lens::Internal {

    namespace {

        // Printable ASCII, so a name is safe in a log line, a file and a protocol message as it is.
        constexpr char firstPrintable = ' ';
        constexpr char lastPrintable = '~';

        bool allowedInName(char c)
        {
            return c >= firstPrintable && c <= lastPrintable;
        }

    } // namespace

    TopicRegistry::TopicRegistry(FrameStore& store) : store_(store)
    {
        topics_.reserve(maxTopics);
    }

    void TopicRegistry::validate(const TopicSpec& spec)
    {
        const std::string name(spec.name);
        if (spec.name.empty()) throw std::invalid_argument("A topic needs a name");
        if (spec.name.size() > TopicRegistry::maxNameLength) throw std::invalid_argument("The topic name '" + name + "' is longer than " + std::to_string(TopicRegistry::maxNameLength) + " characters");
        for (const char c : spec.name) {
            if (!allowedInName(c)) throw std::invalid_argument("The topic name '" + name + "' has a character that is not printable ASCII");
        }
        if (spec.name.front() == ' ' || spec.name.back() == ' ') throw std::invalid_argument("The topic name '" + name + "' starts or ends with a space");
        if (spec.unit.size() > TopicRegistry::maxUnitLength || !std::all_of(spec.unit.begin(), spec.unit.end(), allowedInName)) throw std::invalid_argument("The unit of the topic '" + name + "' is longer than " + std::to_string(TopicRegistry::maxUnitLength) + " characters or not printable ASCII");
        if (spec.label.size() > TopicRegistry::maxLabelLength || !std::all_of(spec.label.begin(), spec.label.end(), allowedInName)) throw std::invalid_argument("The label of the topic '" + name + "' is longer than " + std::to_string(TopicRegistry::maxLabelLength) + " characters or not printable ASCII");
        if (spec.owner.empty()) throw std::invalid_argument("The topic '" + name + "' needs an owner (the part of the engine that emits it)");
        if (spec.level == TelemetryMode::Off) throw std::invalid_argument("The topic '" + name + "' cannot have the level Off: give it the cheapest mode in which it runs (Armed, Watch or Deep)");
    }

    Topic& TopicRegistry::add(const TopicSpec& spec)
    {
        validate(spec);
        if (find(spec.name) != nullptr) throw std::invalid_argument("The topic '" + std::string(spec.name) + "' is already registered");
        if (topics_.size() >= maxTopics) throw std::invalid_argument("Cannot add the topic '" + std::string(spec.name) + "': there are already " + std::to_string(maxTopics) + " topics");
        topics_.push_back(std::unique_ptr<Topic>(new Topic(static_cast<uint32_t>(topics_.size()), spec, store_)));
        return *topics_.back();
    }

    Topic* TopicRegistry::find(std::string_view name)
    {
        for (const auto& topic : topics_) {
            if (topic->name() == name) return topic.get();
        }
        return nullptr;
    }

    const Topic* TopicRegistry::find(std::string_view name) const
    {
        for (const auto& topic : topics_) {
            if (topic->name() == name) return topic.get();
        }
        return nullptr;
    }

    TelemetryMode TopicRegistry::modeFor(const Topic& topic, TelemetryMode engine, bool escalate)
    {
        if (topic.pin_) return *topic.pin_;
        if (engine == TelemetryMode::Off) return TelemetryMode::Off;
        if (escalate && topic.escalates()) return TelemetryMode::Deep;
        return topic.level() <= engine ? engine : TelemetryMode::Off;
    }

    void TopicRegistry::applyModes(TelemetryMode engine, bool escalate)
    {
        for (const auto& topic : topics_) {
            const TelemetryMode wanted = modeFor(*topic, engine, escalate);
            if (wanted == topic->mode_) continue;
            topic->mode_ = wanted;
            if (wanted == TelemetryMode::Off && topic->tracker_) topic->tracker_->reset(); // what it kept is forgotten: the next time it is on, every subject enters
        }
    }

    bool TopicRegistry::pin(std::string_view name, TelemetryMode mode)
    {
        Topic* topic = find(name);
        if (topic == nullptr) return false;
        topic->pin_ = mode;
        return true;
    }

    bool TopicRegistry::unpin(std::string_view name)
    {
        Topic* topic = find(name);
        if (topic == nullptr) return false;
        topic->pin_.reset();
        return true;
    }

    void TopicRegistry::beginRecords()
    {
        for (const auto& topic : topics_) {
            if (topic->tracker_ && topic->on()) topic->tracker_->beginFrame();
        }
    }

    void TopicRegistry::finishRecords(bool snapshot)
    {
        for (const auto& topic : topics_) {
            if (topic->tracker_ && topic->on()) topic->tracker_->finishFrame(topic->id(), snapshot, store_);
        }
    }

} // Lens::Internal

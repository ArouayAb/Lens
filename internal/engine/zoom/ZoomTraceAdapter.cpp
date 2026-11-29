#include "engine/zoom/ZoomTraceAdapter.hpp"

#include <algorithm>
#include <set>
#include "zoom/server/protocol/Protocol.hpp"

namespace Lens::Internal {

    namespace {

        using Json = nlohmann::json;

        Json dataOf(const Signal& signal)
        {
            switch (signal.kind) {
                case SignalKind::Metric: return {{"value", signal.first}};
                case SignalKind::Span: return {{"startMs", signal.first}, {"durationMs", signal.second}, {"depth", signal.depth}, {"detail", signal.record.subject}};
                case SignalKind::Record: return {{"change", recordChangeName(signal.change)}, {"subject", signal.record.subject}, {"values", signal.record.values}};
            }
            return Json::object();
        }

        // Whether a record passes the filters of the query (the filters speak of records only: the other kinds pass).
        bool passes(const Signal& signal, const Zoom::TraceQuery& query)
        {
            if (signal.kind != SignalKind::Record) return !query.subject && query.changes.empty();
            if (query.subject && signal.record.subject != *query.subject) return false;
            return query.changes.empty() || std::find(query.changes.begin(), query.changes.end(), recordChangeName(signal.change)) != query.changes.end();
        }

    } // namespace

    std::vector<Zoom::TraceTopic> ZoomTraceAdapter::topics() const
    {
        std::vector<Zoom::TraceTopic> list;
        const TopicRegistry& registry = core_.topics();
        for (size_t i = 0; i < registry.size(); ++i) {
            const Topic& topic = registry.at(i);
            list.push_back({topic.name(), signalKindName(topic.kind()), topic.owner(), topic.label(), topic.unit(), telemetryModeName(topic.level()), telemetryModeName(topic.mode()), topic.signals(), topic.bytes(), topic.pin().has_value()});
        }
        return list;
    }

    std::vector<std::string> ZoomTraceAdapter::enable(const std::vector<std::string>& names, const std::string& mode)
    {
        std::vector<std::string> unknown;
        for (const std::string& name : names) {
            const Topic* topic = core_.topics().find(name);
            if (topic == nullptr) {
                unknown.push_back(name);
                continue;
            }
            if (mode == "Auto") {
                giveBack(name);
            } else {
                held_.try_emplace(name, topic->pin()); // the first time a client chooses it: what it was before
                const std::optional<TelemetryMode> wanted = mode.empty() ? std::optional<TelemetryMode>(topic->level()) : telemetryModeFromName(mode);
                core_.pinTopic(name, wanted.value_or(topic->level()));
            }
        }
        return unknown;
    }

    void ZoomTraceAdapter::giveBack(const std::string& name)
    {
        const auto held = held_.find(name);
        if (held != held_.end() && held->second) {
            core_.pinTopic(name, *held->second); // the engine had pinned it itself: that stays
        } else {
            core_.unpinTopic(name);
        }
        if (held != held_.end()) held_.erase(held);
    }

    void ZoomTraceAdapter::release(const std::vector<std::string>& names)
    {
        for (const std::string& name : names) {
            if (held_.count(name) != 0) giveBack(name);
        }
    }

    Zoom::TraceAnswer ZoomTraceAdapter::query(const Zoom::TraceQuery& query) const
    {
        Zoom::TraceAnswer answer;
        const FrameStore& store = core_.store();
        if (store.frameCount() == 0) return answer;
        answer.firstFrame = store.frameAt(0).frame();
        answer.lastFrame = store.frameAt(store.frameCount() - 1).frame();
        std::set<uint32_t> wanted;
        for (const std::string& name : query.topics) {
            if (const Topic* topic = core_.topics().find(name)) wanted.insert(topic->id());
        }
        if (!query.topics.empty() && wanted.empty()) return answer; // only names that are not topics: nothing matches
        for (size_t at = 0; at < store.frameCount(); ++at) {
            const FrameStore::FrameView frame = store.frameAt(at);
            if ((query.from && frame.frame() < *query.from) || (query.to && frame.frame() > *query.to)) continue;
            for (size_t i = 0; i < frame.size(); ++i) {
                const Signal& signal = frame[i];
                if ((!wanted.empty() && wanted.count(signal.topic) == 0) || !passes(signal, query)) continue;
                if (answer.records.size() >= query.limit) {
                    answer.truncated = true;
                    return answer;
                }
                answer.records.push_back({{"frame", Zoom::uint64Text(frame.frame())}, {"topic", core_.topics().at(signal.topic).name()}, {"data", dataOf(signal)}});
            }
        }
        return answer;
    }

} // Lens::Internal

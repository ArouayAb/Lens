#include "zoom/server/trace/TraceMethods.hpp"

#include <algorithm>
#include <iterator>
#include "zoom/server/protocol/Protocol.hpp"

namespace Zoom {

    namespace {

        using Json = nlohmann::json;

        // The limits of what a client may ask: how many topics at once, how long a name, how many records come back.
        constexpr size_t maxTopicNames = 64;
        constexpr size_t maxTopicNameLength = 64;
        constexpr size_t maxQueryRecords = 1000;
        constexpr size_t defaultQueryRecords = 200;
        // The changes a record can tell, as the engine names them (a test of the engine's adapter checks that its names are these).
        constexpr const char* recordChanges[] = {"entered", "left", "changed", "snapshot"};

        Json topicNamesSchema(const char* what, size_t minimum)
        {
            return {{"type", "array"}, {"minItems", minimum}, {"maxItems", maxTopicNames}, {"items", {{"type", "string"}, {"minLength", 1}, {"maxLength", maxTopicNameLength}}}, {"description", what}};
        }

        Json filterProperties()
        {
            return {{"subject", {{"type", "integer"}, {"minimum", 0}, {"description", "only the records about this thing (an entity number)"}}},
                    {"changes", {{"type", "array"}, {"maxItems", std::size(recordChanges)}, {"items", {{"enum", Json(std::vector<std::string>(std::begin(recordChanges), std::end(recordChanges)))}}}, {"description", "only these changes of a record: entered, left, changed, snapshot"}}}};
        }

        std::vector<std::string> namesOf(const Json& params, const char* key)
        {
            return params.contains(key) ? params[key].get<std::vector<std::string>>() : std::vector<std::string>{};
        }

        TraceQuery queryOf(const Json& params)
        {
            TraceQuery query;
            query.topics = namesOf(params, "topics");
            if (params.contains("from")) query.from = std::stoull(params["from"].get<std::string>());
            if (params.contains("to")) query.to = std::stoull(params["to"].get<std::string>());
            if (params.contains("filter")) {
                const Json& filter = params["filter"];
                if (filter.contains("subject")) query.subject = filter["subject"].get<uint64_t>();
                query.changes = namesOf(filter, "changes");
            }
            query.limit = params.value("limit", defaultQueryRecords);
            return query;
        }

        Json topicJson(const TraceTopic& topic)
        {
            return {{"name", topic.name}, {"kind", topic.kind}, {"owner", topic.owner}, {"label", topic.label}, {"unit", topic.unit}, {"level", topic.level}, {"mode", topic.mode}, {"signals", topic.signals}, {"bytes", topic.bytes}, {"pinned", topic.pinned}};
        }

        void addTopics(MethodTable& table, TraceHost& host)
        {
            const Json topicSchema = Json::parse(R"({"type":"object","required":["name","kind","owner","label","unit","level","mode","signals","bytes"],"properties":{"name":{"type":"string"},"kind":{"type":"string"},"owner":{"type":"string"},"label":{"type":"string"},"unit":{"type":"string"},"level":{"type":"string"},"mode":{"type":"string"},"signals":{"type":"integer","minimum":0},"bytes":{"type":"integer","minimum":0},"pinned":{"type":"boolean"}}})");
            const Json result = {{"type", "object"}, {"required", {"topics"}}, {"properties", {{"topics", {{"type", "array"}, {"items", topicSchema}}}}}};
            const Json example = {{"topics", {{{"name", "lights.kept"}, {"kind", "record"}, {"owner", "lighting"}, {"label", "Lights kept"}, {"unit", ""}, {"level", "Watch"}, {"mode", "Off"}, {"signals", 0}, {"bytes", 0}, {"pinned", false}}}}};
            table.addCore(makeMethod("trace.topics", "Lists every topic the engine can tell about (a span, a metric or a record), who owns it, the cheapest mode it runs in (its level) and what it is doing now. A new topic of the engine appears here with no change to the protocol.", Role::Observer,
                                     Json::parse(R"({"type":"object","additionalProperties":false,"properties":{}})"), result, Json::array({{{"params", Json::object()}, {"result", example}}}), {}, [&host](const Request&, CallContext&) {
                                         Json topics = Json::array();
                                         for (const TraceTopic& topic : host.topics()) topics.push_back(topicJson(topic));
                                         return HandlerResult{{{"topics", std::move(topics)}}, {}, false};
                                     }));
        }

        void addEnable(MethodTable& table, TraceHost& host, TracePins& pins)
        {
            const Json params = {{"type", "object"}, {"required", {"topics"}}, {"additionalProperties", false},
                                 {"properties", {{"topics", topicNamesSchema("the names of the topics (see trace.topics)", 1)}, {"mode", {{"enum", {"Armed", "Watch", "Deep", "Off", "Auto"}}, {"description", "the mode to run them in; Off turns them off; Auto lets the engine's own mode decide again. Default: the level of each topic"}}}}}};
            const Json result = Json::parse(R"({"type":"object","required":["enabled"],"properties":{"enabled":{"type":"array","items":{"type":"string"}}}})");
            table.addCore(makeMethod("trace.enable", "Turns topics on (in the mode given, or the level of each), off, or back to the engine's own choice. When the client that turned them on goes away they go back to the engine's own choice at the next frame. The change takes effect at the start of the next frame, and what the topics store is kept by the engine for the frames it remembers. A name that is not a topic is refused.", Role::Controller, params, result,
                                     Json::array({{{"params", {{"topics", {"lights.kept"}}}}, {"result", {{"enabled", {"lights.kept"}}}}}}), {ErrorCode::BadParams}, [&host, &pins](const Request& request, CallContext& context) {
                                         const std::vector<std::string> names = namesOf(request.params, "topics");
                                         const std::string mode = request.params.value("mode", std::string());
                                         const std::vector<std::string> unknown = host.enable(names, mode);
                                         if (!unknown.empty()) throw MethodError(ErrorCode::BadParams, "there is no topic named " + unknown.front() + ": trace.topics lists them", {{"unknown", unknown}});
                                         pins.chose(context.connection, names, mode == "Auto");
                                         return HandlerResult{{{"enabled", names}}, {}, false};
                                     }));
        }

        void addQuery(MethodTable& table, TraceHost& host)
        {
            Json properties = {{"topics", topicNamesSchema("the topics to read (none: all of them)", 0)},
                               {"from", {{"type", "string"}, {"format", "uint64"}, {"description", "the first frame (default: the oldest the engine remembers)"}}},
                               {"to", {{"type", "string"}, {"format", "uint64"}, {"description", "the last frame (default: the newest)"}}},
                               {"limit", {{"type", "integer"}, {"minimum", 1}, {"maximum", maxQueryRecords}, {"description", "at most this many records (default 200)"}}},
                               {"filter", {{"type", "object"}, {"additionalProperties", false}, {"properties", filterProperties()}}}};
            const Json params = {{"type", "object"}, {"additionalProperties", false}, {"properties", properties}};
            const Json result = Json::parse(R"({"type":"object","required":["records","truncated"],"properties":{"firstFrame":{"type":"string","format":"uint64"},"lastFrame":{"type":"string","format":"uint64"},"records":{"type":"array","items":{"type":"object","required":["frame","topic","data"],"properties":{"frame":{"type":"string","format":"uint64"},"topic":{"type":"string"},"data":{"type":"object"}}}},"truncated":{"type":"boolean"}}})");
            const Json example = {{"firstFrame", "10"}, {"lastFrame", "12"}, {"truncated", false}, {"records", {{{"frame", "11"}, {"topic", "lights.kept"}, {"data", {{"change", "entered"}, {"subject", 87}, {"values", {3, 0, 0, 0}}}}}}}};
            table.addCore(makeMethod("trace.query", "Reads the records of frames that have already gone by: what the topics stored, in the frames the engine still remembers (the topic had to be on at the time; trace.topics says which are). Needs no earlier subscription. Filter by topic, by frames, by the thing a record is about and by the kind of change.",
                                     Role::Observer, params, result, Json::array({{{"params", {{"topics", {"lights.kept"}}, {"from", "10"}, {"to", "12"}}}, {"result", example}}}), {}, [&host](const Request& request, CallContext&) {
                                         const TraceAnswer answer = host.query(queryOf(request.params));
                                         Json out = {{"records", answer.records}, {"truncated", answer.truncated}};
                                         if (answer.firstFrame) out["firstFrame"] = uint64Text(*answer.firstFrame);
                                         if (answer.lastFrame) out["lastFrame"] = uint64Text(*answer.lastFrame);
                                         return HandlerResult{std::move(out), {}, false};
                                     }));
        }

        void addSubscribe(MethodTable& table, TraceHost& host, TraceSubscriptions& subscriptions)
        {
            const Json params = {{"type", "object"}, {"required", {"topics"}}, {"additionalProperties", false},
                                 {"properties", {{"topics", topicNamesSchema("the topics to be told of; none ends the subscription", 0)}, {"filter", {{"type", "object"}, {"additionalProperties", false}, {"properties", filterProperties()}}}}}};
            const Json result = Json::parse(R"({"type":"object","required":["subscribed"],"properties":{"subscribed":{"type":"array","items":{"type":"string"}}}})");
            table.addCore(makeMethod("trace.subscribe", "From the next frame on, sends a `trace` event with the records of each new frame for these topics (at most 500 a frame; the event says when there were more). One subscription for each connection: asking again replaces it, and asking for no topic ends it. The topics have to be on (trace.enable).",
                                     Role::Controller, params, result, Json::array({{{"params", {{"topics", {"lights.kept"}}}}, {"result", {{"subscribed", {"lights.kept"}}}}}}), {ErrorCode::Busy, ErrorCode::BadParams}, [&host, &subscriptions](const Request& request, CallContext& context) {
                                         TraceQuery what = queryOf(request.params);
                                         const std::vector<TraceTopic> known = host.topics();
                                         for (const std::string& name : what.topics) {
                                             if (std::none_of(known.begin(), known.end(), [&](const TraceTopic& topic) { return topic.name == name; })) throw MethodError(ErrorCode::BadParams, "there is no topic named " + name + ": trace.topics lists them", {{"unknown", {name}}});
                                         }
                                         if (!subscriptions.subscribe(context.connection, what, host)) throw MethodError(ErrorCode::Busy, "there are already too many subscriptions: end one with trace.subscribe and no topic");
                                         return HandlerResult{{{"subscribed", what.topics}}, {}, false};
                                     }));
        }

    } // namespace

    void registerTraceMethods(MethodTable& table, TraceHost& host, TraceSubscriptions& subscriptions, TracePins& pins)
    {
        addTopics(table, host);
        addEnable(table, host, pins);
        addQuery(table, host);
        addSubscribe(table, host, subscriptions);
    }

} // Zoom

#include "zoom/server/events/EventMethods.hpp"

#include <algorithm>
#include <iterator>
#include "zoom/server/protocol/Protocol.hpp"

namespace Zoom {

    namespace {

        using Json = nlohmann::json;

        // The levels of the log, from the lowest up (the names the engine's log has).
        constexpr const char* logLevels[] = {"trace", "debug", "info", "warn", "error"};

        size_t levelRank(const std::string& name)
        {
            return static_cast<size_t>(std::find(std::begin(logLevels), std::end(logLevels), name) - std::begin(logLevels));
        }

        constexpr size_t maxRead = 500;
        constexpr size_t defaultRead = 100;

        Json cursorSchema()
        {
            return {{"type", "string"}, {"format", "uint64"}, {"description", "the number of the last event already seen (0 or none: from the oldest the engine kept)"}};
        }

        Json maxSchema()
        {
            return {{"type", "integer"}, {"minimum", 1}, {"maximum", maxRead}, {"description", "at most this many (default 100)"}};
        }

        uint64_t sinceOf(const Json& params)
        {
            return params.contains("since") ? std::stoull(params["since"].get<std::string>()) : 0;
        }

        Json pageJson(const EventRing::Page& page, const char* listName, bool withKind)
        {
            Json list = Json::array();
            for (const Event& event : page.events) {
                Json item = {{"seq", uint64Text(event.seq)}};
                if (withKind) {
                    item["kind"] = event.kind;
                    item["data"] = event.data;
                } else {
                    item["level"] = event.data.value("level", std::string());
                    item["text"] = event.data.value("text", std::string());
                }
                list.push_back(std::move(item));
            }
            Json out = {{listName, std::move(list)}, {"next", uint64Text(page.next)}, {"lost", page.lost}};
            if (page.first != 0) out["first"] = uint64Text(page.first);
            return out;
        }

        void addRead(MethodTable& table, const EventLog& log)
        {
            const Json params = {{"type", "object"}, {"additionalProperties", false}, {"properties", {{"since", cursorSchema()}, {"max", maxSchema()}}}};
            const Json result = Json::parse(R"({"type":"object","required":["events","next","lost"],"properties":{"events":{"type":"array","items":{"type":"object","required":["seq","kind","data"],"properties":{"seq":{"type":"string","format":"uint64"},"kind":{"type":"string"},"data":{"type":"object"}}}},"next":{"type":"string","format":"uint64"},"first":{"type":"string","format":"uint64"},"lost":{"type":"boolean"}}})");
            const Json example = {{"events", {{{"seq", "4"}, {"kind", "state"}, {"data", {{"state", "paused"}, {"frame", "120"}}}}}}, {"next", "4"}, {"first", "1"}, {"lost", false}};
            table.addCore(makeMethod("events.read", "Reads the events after a cursor: what the engine said (its state changing, a hitch, the progress of a long step, the warnings and errors of its log). Each has a number that is never used twice in the session; ask again with `next` "
                                                    "to get only what is new, also after a reconnect. `lost` says that events after the cursor were overwritten before they were read. The same events are pushed to a client that is connected.",
                                     Role::Observer, params, result, Json::array({{{"params", {{"since", "3"}, {"max", 10}}}, {"result", example}}}), {}, [&log](const Request& request, CallContext&) {
                                         return HandlerResult{pageJson(log.events().read(sinceOf(request.params), request.params.value("max", defaultRead)), "events", true), {}, false};
                                     }));
        }

        void addLog(MethodTable& table, const EventLog& log)
        {
            const Json params = {{"type", "object"}, {"additionalProperties", false},
                                 {"properties", {{"level", {{"enum", Json(std::vector<std::string>(std::begin(logLevels), std::end(logLevels)))}, {"description", "only lines of this level and above (default warn: the engine keeps its warnings and errors)"}}}, {"since", cursorSchema()}, {"max", maxSchema()}}}};
            const Json result = Json::parse(R"({"type":"object","required":["lines","next","lost"],"properties":{"lines":{"type":"array","items":{"type":"object","required":["seq","level","text"],"properties":{"seq":{"type":"string","format":"uint64"},"level":{"type":"string"},"text":{"type":"string"}}}},"next":{"type":"string","format":"uint64"},"first":{"type":"string","format":"uint64"},"lost":{"type":"boolean"}}})");
            const Json example = {{"lines", {{{"seq", "7"}, {"level", "error"}, {"text", "Assets::createMesh failed: the name 'ground' is already taken"}}}}, {"next", "7"}, {"first", "2"}, {"lost", false}};
            table.addCore(makeMethod("engine.log", "Reads the recent lines of the engine's log, from a ring (the oldest are overwritten): its warnings and errors, with the reason, as the engine wrote them. Use `next` as `since` to get only what is new.",
                                     Role::Observer, params, result, Json::array({{{"params", {{"level", "error"}, {"since", "5"}}}, {"result", example}}}), {}, [&log](const Request& request, CallContext&) {
                                         const std::string level = request.params.value("level", std::string("warn"));
                                         EventRing::Page page = log.lines().read(sinceOf(request.params), request.params.value("max", defaultRead));
                                         std::vector<Event> kept;
                                         for (Event& event : page.events) {
                                             if (levelRank(event.data.value("level", std::string())) >= levelRank(level)) kept.push_back(std::move(event));
                                         }
                                         page.events = std::move(kept);
                                         return HandlerResult{pageJson(page, "lines", false), {}, false};
                                     }));
        }

    } // namespace

    void registerEventMethods(MethodTable& table, const EventLog& log)
    {
        addRead(table, log);
        addLog(table, log);
    }

} // Zoom

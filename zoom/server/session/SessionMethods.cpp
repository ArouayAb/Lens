#include "zoom/server/session/SessionMethods.hpp"

#include <algorithm>
#include <cstdio>
#include "zoom/server/protocol/Protocol.hpp"

namespace Zoom {

    namespace {

        using Json = nlohmann::json;

        constexpr double defaultStepDelta = 1.0 / 60.0;
        constexpr double smallestDelta = 0.0001; // a frame of a tenth of a millisecond
        constexpr double largestDelta = 1.0;     // and of a second: more is a mistake
        constexpr uint64_t mostStepFrames = 10'000'000;

        std::string hashText(uint64_t value)
        {
            char text[17];
            std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(value));
            return text;
        }

        Json clockJson(const Session& session) { return session.fixedDelta() ? Json(*session.fixedDelta()) : Json(nullptr); }

        Json modeNames(const std::vector<InspectMode>& modes)
        {
            Json names = Json::array();
            for (const InspectMode mode : modes) names.push_back(inspectModeName(mode));
            return names;
        }

        Json stateJson(const Session& session, const SessionHost& host)
        {
            return {{"state", runModeName(session.mode())}, {"frame", uint64Text(host.frame())}, {"time", host.time()}, {"delta", host.deltaTime()},
                    {"seed", uint64Text(session.seed())}, {"fixedClock", session.fixedDelta().has_value()}, {"fixedDelta", clockJson(session)}, {"mode", inspectModeName(session.inspectMode())}};
        }

        const Json noParams = {{"type", "object"}, {"additionalProperties", false}};

        // What session.state, pause and run answer: the state of the session.
        Json stateSchema()
        {
            return {{"type", "object"},
                    {"required", {"state", "frame", "time", "delta", "seed", "fixedClock", "fixedDelta", "mode"}},
                    {"properties",
                     {{"state", {{"enum", {"running", "paused", "stepping"}}}}, {"frame", {{"type", "string"}, {"format", "uint64"}}}, {"time", {{"type", "number"}}}, {"delta", {{"type", "number"}}},
                      {"seed", {{"type", "string"}, {"format", "uint64"}}}, {"fixedClock", {{"type", "boolean"}}}, {"fixedDelta", {{"type", {"number", "null"}}}}, {"mode", {{"enum", modeNames(allInspectModes())}}}}}};
        }

        Json stateExample()
        {
            return {{"state", "paused"}, {"frame", "120"}, {"time", 2.0}, {"delta", 1.0 / 60.0}, {"seed", "0"}, {"fixedClock", true}, {"fixedDelta", 1.0 / 60.0}, {"mode", "Armed"}};
        }

        Json stateExamples() { return Json::array({{{"params", Json::object()}, {"result", stateExample()}}}); }

        void addState(MethodTable& table, Session& session, SessionHost& host)
        {
            table.addCore(makeMethod("session.state", "Says whether the engine is running, paused or stepping, the frame it is at, its time, the seed, the clock and the inspect mode.", Role::Observer, noParams, stateSchema(), stateExamples(), {},
                                     [&session, &host](const Request&, CallContext&) { return HandlerResult{stateJson(session, host), {}, false}; }));
        }

        void addPause(MethodTable& table, Session& session, SessionHost& host)
        {
            table.addCore(makeMethod("session.pause", "Holds the engine at the start of the next frame, so that it can be looked at and stepped.", Role::Controller, noParams, stateSchema(), stateExamples(), {ErrorCode::Busy},
                                     [&session, &host](const Request&, CallContext&) {
                                         if (!session.pause()) throw MethodError(ErrorCode::Busy, "a step is running: wait for it, or cancel it, before pausing");
                                         return HandlerResult{stateJson(session, host), {}, false};
                                     }));
        }

        void addRun(MethodTable& table, Session& session, SessionHost& host)
        {
            table.addCore(makeMethod("session.run", "Lets a paused engine run by itself again.", Role::Controller, noParams, stateSchema(), stateExamples(), {ErrorCode::Busy},
                                     [&session, &host](const Request&, CallContext&) {
                                         if (!session.run()) throw MethodError(ErrorCode::Busy, "a step is running: wait for it, or cancel it, before running");
                                         return HandlerResult{stateJson(session, host), {}, false};
                                     }));
        }

        void addQuit(MethodTable& table, SessionHost& host)
        {
            table.addCore(makeMethod("session.quit", "Ends the program, as if its window had been closed.", Role::Controller, noParams, Json::parse(R"({"type":"object","required":["quitting"],"properties":{"quitting":{"type":"boolean"}}})"),
                                     Json::array({{{"params", Json::object()}, {"result", {{"quitting", true}}}}}), {}, [&host](const Request&, CallContext&) {
                                         host.requestQuit();
                                         return HandlerResult{{{"quitting", true}}, {}, false};
                                     }));
        }

        void addStep(MethodTable& table, Session& session, SessionHost& host)
        {
            const Json params = {{"type", "object"},
                                 {"required", {"frames"}},
                                 {"additionalProperties", false},
                                 {"properties", {{"frames", {{"type", "integer"}, {"minimum", 1}, {"maximum", mostStepFrames}}}, {"delta", {{"type", "number"}, {"minimum", smallestDelta}, {"maximum", largestDelta}}}}}};
            table.addCore(makeMethod(
                "session.step", "Runs exactly `frames` frames with a fixed delta, then pauses again. Nothing else runs in the middle; the answer comes when the last frame is done, and long steps send progress events.", Role::Controller, params,
                Json::parse(R"({"type":"object","required":["frames","frame","time"],"properties":{"frames":{"type":"integer"},"frame":{"type":"string","format":"uint64"},"time":{"type":"number"}}})"),
                Json::array({{{"params", {{"frames", 10}}}, {"result", {{"frames", 10}, {"frame", "130"}, {"time", 2.1666666666666665}}}}}), {ErrorCode::NotPaused, ErrorCode::Cancelled},
                [&session, &host](const Request& request, CallContext& context) {
                    const uint64_t frames = request.params["frames"].get<uint64_t>();
                    const double delta = request.params.contains("delta") ? request.params["delta"].get<double>() : session.fixedDelta().value_or(defaultStepDelta);
                    if (session.mode() != RunMode::Paused) throw MethodError(ErrorCode::NotPaused, "the engine must be paused to step it: call session.pause first", {{"state", runModeName(session.mode())}});
                    host.setManualDelta(delta);
                    session.step(host.frame(), frames, context.connection, context.cancelled);
                    HandlerResult result;
                    result.deferred = true; // answered when the frames are done
                    return result;
                }));
        }

        void addSetSeed(MethodTable& table, Session& session)
        {
            table.addCore(makeMethod("session.setSeed", "Sets the seed of the session: a game reads it to make the same random choices on every run. The engine itself uses none.", Role::Controller,
                                     Json::parse(R"({"type":"object","required":["seed"],"additionalProperties":false,"properties":{"seed":{"type":"string","format":"uint64"}}})"),
                                     Json::parse(R"({"type":"object","required":["seed"],"properties":{"seed":{"type":"string","format":"uint64"}}})"), Json::array({{{"params", {{"seed", "42"}}}, {"result", {{"seed", "42"}}}}}), {},
                                     [&session](const Request& request, CallContext&) {
                                         uint64_t seed = 0;
                                         if (!parseUint64Text(request.params["seed"].get<std::string>(), seed)) throw MethodError(ErrorCode::BadParams, "seed is a whole number written as text");
                                         session.setSeed(seed);
                                         return HandlerResult{{{"seed", uint64Text(seed)}}, {}, false};
                                     }));
        }

        void addSetClock(MethodTable& table, Session& session, SessionHost& host)
        {
            const Json params = {{"type", "object"},
                                 {"additionalProperties", false},
                                 {"properties", {{"fixedDelta", {{"type", "number"}, {"minimum", smallestDelta}, {"maximum", largestDelta}}}, {"real", {{"type", "boolean"}}}}}};
            table.addCore(makeMethod("session.setClock", "Makes every frame last exactly `fixedDelta` seconds (so that runs repeat exactly), or with `real` true goes back to the machine's clock.", Role::Controller, params,
                                     Json::parse(R"({"type":"object","required":["fixedClock","fixedDelta"],"properties":{"fixedClock":{"type":"boolean"},"fixedDelta":{"type":["number","null"]}}})"),
                                     Json::array({{{"params", {{"fixedDelta", 1.0 / 60.0}}}, {"result", {{"fixedClock", true}, {"fixedDelta", 1.0 / 60.0}}}}}), {ErrorCode::Busy}, [&session, &host](const Request& request, CallContext&) {
                                         const bool fixed = request.params.contains("fixedDelta");
                                         const bool real = request.params.value("real", false);
                                         if (fixed == real) throw MethodError(ErrorCode::BadParams, "give fixedDelta (seconds), or real true, one of the two");
                                         if (session.mode() == RunMode::Stepping) throw MethodError(ErrorCode::Busy, "a step is running: wait for it before changing the clock");
                                         session.setFixedDelta(fixed ? std::optional<double>(request.params["fixedDelta"].get<double>()) : std::nullopt);
                                         host.setManualDelta(session.fixedDelta());
                                         return HandlerResult{{{"fixedClock", session.fixedDelta().has_value()}, {"fixedDelta", clockJson(session)}}, {}, false};
                                     }));
        }

        void addSetInspectMode(MethodTable& table, Session& session, SessionHost& host)
        {
            const Json params = {{"type", "object"}, {"required", {"mode"}}, {"additionalProperties", false}, {"properties", {{"mode", {{"enum", modeNames(allInspectModes())}, {"description", "Armed, Watch or Deep, from the cheapest up"}}}}}};
            const Json result = Json::parse(R"({"type":"object","required":["mode","supported"],"properties":{"mode":{"type":"string"},"supported":{"type":"array","items":{"type":"string"}}}})");
            table.addCore(makeMethod(
                "session.setInspectMode", "Chooses how much the inspector does: Armed (only answers requests), Watch (cheap topics and the frame thumbnail) or Deep (per-object records for a short window). The result lists the modes this engine has; a mode it does not have is refused.",
                Role::Controller, params, result, Json::array({{{"params", {{"mode", "Armed"}}}, {"result", {{"mode", "Armed"}, {"supported", {"Armed"}}}}}}), {ErrorCode::Unsupported}, [&session, &host](const Request& request, CallContext&) {
                    const std::optional<InspectMode> wanted = inspectModeFromName(request.params["mode"].get<std::string>());
                    const std::vector<InspectMode> supported = host.supportedModes();
                    if (!wanted || std::find(supported.begin(), supported.end(), *wanted) == supported.end()) {
                        throw MethodError(ErrorCode::Unsupported, "this engine does not have the " + request.params["mode"].get<std::string>() + " mode: choose one of the modes it has (the result of a successful call lists them)", {{"supported", modeNames(supported)}});
                    }
                    if (*wanted != session.inspectMode()) {
                        session.setInspectMode(*wanted);
                        host.modeChanged(*wanted);
                    }
                    return HandlerResult{{{"mode", inspectModeName(*wanted)}, {"supported", modeNames(supported)}}, {}, false};
                }));
        }

        void addHash(MethodTable& table, SessionHost& host)
        {
            table.addCore(makeMethod("session.hash", "A hash of the state of the engine, to tell whether two runs ended in the same state. `world` covers the entities and their transforms, `physics` the bodies, `all` both.", Role::Observer,
                                     Json::parse(R"({"type":"object","additionalProperties":false,"properties":{"scope":{"enum":["world","physics","all"]}}})"),
                                     Json::parse(R"({"type":"object","required":["hash","scope","frame"],"properties":{"hash":{"type":"string","minLength":16,"maxLength":16},"scope":{"type":"string"},"frame":{"type":"string","format":"uint64"}}})"),
                                     Json::array({{{"params", {{"scope", "all"}}}, {"result", {{"hash", "9ae16a3b2f90404f"}, {"scope", "all"}, {"frame", "130"}}}}}), {}, [&host](const Request& request, CallContext&) {
                                         const std::string scope = request.params.value("scope", std::string("all"));
                                         const HashScope which = scope == "world" ? HashScope::World : scope == "physics" ? HashScope::Physics : HashScope::All;
                                         return HandlerResult{{{"hash", hashText(host.hash(which))}, {"scope", scope}, {"frame", uint64Text(host.frame())}}, {}, false};
                                     }));
        }

    } // namespace

    void registerSessionMethods(MethodTable& table, Session& session, SessionHost& host)
    {
        addState(table, session, host);
        addPause(table, session, host);
        addRun(table, session, host);
        addQuit(table, host);
        addStep(table, session, host);
        addSetSeed(table, session);
        addSetClock(table, session, host);
        addSetInspectMode(table, session, host);
        addHash(table, host);
    }

} // Zoom

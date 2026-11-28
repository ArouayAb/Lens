#include "inspect/session/SessionMethods.hpp"

#include <cstdio>
#include "inspect/protocol/Protocol.hpp"

namespace Lens::Internal::Inspect {

    namespace {

        using Json = nlohmann::json;

        constexpr double defaultStepDelta = 1.0 / 60.0;

        std::string hashText(uint64_t value)
        {
            char text[17];
            std::snprintf(text, sizeof(text), "%016llx", static_cast<unsigned long long>(value));
            return text;
        }

        Json clockJson(const Session& session) { return session.fixedDelta() ? Json(*session.fixedDelta()) : Json(nullptr); }

        Json stateJson(const Session& session, const SessionHost& host)
        {
            return {{"state", runModeName(session.mode())}, {"frame", uint64Text(host.frame())}, {"time", host.time()}, {"delta", host.deltaTime()},
                    {"seed", uint64Text(session.seed())}, {"fixedClock", session.fixedDelta().has_value()}, {"fixedDelta", clockJson(session)}, {"mode", "Armed"}};
        }

        Method make(const char* name, const char* summary, Role role, Json params, Json result, Json examples, std::vector<ErrorCode> errors, Handler handler)
        {
            Method method;
            method.info.name = name;
            method.info.since = "1.0";
            method.info.summary = summary;
            method.info.role = role;
            method.info.paramsSchema = std::move(params);
            method.info.resultSchema = std::move(result);
            method.info.examples = std::move(examples);
            method.info.errors = std::move(errors);
            method.handler = std::move(handler);
            return method;
        }

        const Json noParams = {{"type", "object"}, {"additionalProperties", false}};

    } // namespace

    void registerSessionMethods(MethodTable& table, Session& session, SessionHost& host)
    {
        const Json stateSchema = Json::parse(R"({"type":"object","required":["state","frame","time","delta","seed","fixedClock","fixedDelta","mode"],"properties":{
            "state":{"enum":["running","paused","stepping"]},"frame":{"type":"string","format":"uint64"},"time":{"type":"number"},"delta":{"type":"number"},
            "seed":{"type":"string","format":"uint64"},"fixedClock":{"type":"boolean"},"fixedDelta":{"type":["number","null"]},"mode":{"type":"string"}}})");
        const Json stateExample = Json::parse(R"({"state":"paused","frame":"120","time":2.0,"delta":0.016666666666666666,"seed":"0","fixedClock":true,"fixedDelta":0.016666666666666666,"mode":"Armed"})");

        table.addCore(make("session.state", "Says whether the engine is running, paused or stepping, the frame it is at, its time, the seed and the clock.", Role::Observer, noParams, stateSchema,
                           Json::array({{{"params", Json::object()}, {"result", stateExample}}}), {},
                           [&session, &host](const Request&, CallContext&) { return HandlerResult{stateJson(session, host), {}, false}; }));

        table.addCore(make("session.pause", "Holds the engine at the start of the next frame, so that it can be looked at and stepped.", Role::Controller, noParams, stateSchema,
                           Json::array({{{"params", Json::object()}, {"result", stateExample}}}), {ErrorCode::Busy},
                           [&session, &host](const Request&, CallContext&) {
                               if (!session.pause()) throw MethodError(ErrorCode::Busy, "a step is running: wait for it, or cancel it, before pausing");
                               return HandlerResult{stateJson(session, host), {}, false};
                           }));

        table.addCore(make("session.run", "Lets a paused engine run by itself again.", Role::Controller, noParams, stateSchema, Json::array({{{"params", Json::object()}, {"result", stateExample}}}), {ErrorCode::Busy},
                           [&session, &host](const Request&, CallContext&) {
                               if (!session.run()) throw MethodError(ErrorCode::Busy, "a step is running: wait for it, or cancel it, before running");
                               return HandlerResult{stateJson(session, host), {}, false};
                           }));

        table.addCore(make("session.quit", "Ends the program, as if its window had been closed.", Role::Controller, noParams, Json::parse(R"({"type":"object","required":["quitting"],"properties":{"quitting":{"type":"boolean"}}})"),
                           Json::array({{{"params", Json::object()}, {"result", {{"quitting", true}}}}}), {},
                           [&host](const Request&, CallContext&) {
                               host.requestQuit();
                               return HandlerResult{{{"quitting", true}}, {}, false};
                           }));

        table.addCore(make("session.step", "Runs exactly `frames` frames with a fixed delta, then pauses again. Nothing else runs in the middle; the answer comes when the last frame is done, and long steps send progress events.",
                           Role::Controller,
                           Json::parse(R"({"type":"object","required":["frames"],"additionalProperties":false,"properties":{"frames":{"type":"integer","minimum":1,"maximum":10000000},"delta":{"type":"number","minimum":0.0001,"maximum":1}}})"),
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

        table.addCore(make("session.setSeed", "Sets the seed of the session: a game reads it to make the same random choices on every run. The engine itself uses none.", Role::Controller,
                           Json::parse(R"({"type":"object","required":["seed"],"additionalProperties":false,"properties":{"seed":{"type":"string","format":"uint64"}}})"),
                           Json::parse(R"({"type":"object","required":["seed"],"properties":{"seed":{"type":"string","format":"uint64"}}})"),
                           Json::array({{{"params", {{"seed", "42"}}}, {"result", {{"seed", "42"}}}}}), {},
                           [&session](const Request& request, CallContext&) {
                               uint64_t seed = 0;
                               if (!parseUint64Text(request.params["seed"].get<std::string>(), seed)) throw MethodError(ErrorCode::BadParams, "seed is a whole number written as text");
                               session.setSeed(seed);
                               return HandlerResult{{{"seed", uint64Text(seed)}}, {}, false};
                           }));

        table.addCore(make("session.setClock", "Makes every frame last exactly `fixedDelta` seconds (so that runs repeat exactly), or with `real` true goes back to the machine's clock.", Role::Controller,
                           Json::parse(R"({"type":"object","additionalProperties":false,"properties":{"fixedDelta":{"type":"number","minimum":0.0001,"maximum":1},"real":{"type":"boolean"}}})"),
                           Json::parse(R"({"type":"object","required":["fixedClock","fixedDelta"],"properties":{"fixedClock":{"type":"boolean"},"fixedDelta":{"type":["number","null"]}}})"),
                           Json::array({{{"params", {{"fixedDelta", 0.016666666666666666}}}, {"result", {{"fixedClock", true}, {"fixedDelta", 0.016666666666666666}}}}}), {ErrorCode::Busy},
                           [&session, &host](const Request& request, CallContext&) {
                               const bool fixed = request.params.contains("fixedDelta");
                               const bool real = request.params.value("real", false);
                               if (fixed == real) throw MethodError(ErrorCode::BadParams, "give fixedDelta (seconds), or real true, one of the two");
                               if (session.mode() == RunMode::Stepping) throw MethodError(ErrorCode::Busy, "a step is running: wait for it before changing the clock");
                               session.setFixedDelta(fixed ? std::optional<double>(request.params["fixedDelta"].get<double>()) : std::nullopt);
                               host.setManualDelta(session.fixedDelta());
                               return HandlerResult{{{"fixedClock", session.fixedDelta().has_value()}, {"fixedDelta", clockJson(session)}}, {}, false};
                           }));

        table.addCore(make("session.hash", "A hash of the state of the engine, to tell whether two runs ended in the same state. `world` covers the entities and their transforms, `physics` the bodies, `all` both.",
                           Role::Observer,
                           Json::parse(R"({"type":"object","additionalProperties":false,"properties":{"scope":{"enum":["world","physics","all"]}}})"),
                           Json::parse(R"({"type":"object","required":["hash","scope","frame"],"properties":{"hash":{"type":"string","minLength":16,"maxLength":16},"scope":{"type":"string"},"frame":{"type":"string","format":"uint64"}}})"),
                           Json::array({{{"params", {{"scope", "all"}}}, {"result", {{"hash", "9ae16a3b2f90404f"}, {"scope", "all"}, {"frame", "130"}}}}}), {},
                           [&host](const Request& request, CallContext&) {
                               const std::string scope = request.params.value("scope", std::string("all"));
                               const HashScope which = scope == "world" ? HashScope::World : scope == "physics" ? HashScope::Physics : HashScope::All;
                               return HandlerResult{{{"hash", hashText(host.hash(which))}, {"scope", scope}, {"frame", uint64Text(host.frame())}}, {}, false};
                           }));
    }

} // Lens::Internal::Inspect

#include "zoom/server/plan/PlanMethods.hpp"

#include "zoom/server/protocol/Protocol.hpp"

namespace Zoom {

    void registerPlanMethods(MethodTable& table, PlanRunner& runner)
    {
        using Json = nlohmann::json;
        const Json result = Json::parse(R"({"type":"object","required":["ok","stepsRun","stepsTotal","results","frame"],"properties":{"ok":{"type":"boolean"},"stepsRun":{"type":"integer"},"stepsTotal":{"type":"integer"},"failedAt":{"type":"integer"},"results":{"type":"array","items":{"type":"object"}},"frame":{"type":"string","format":"uint64"}}})");
        const Json example = {{"params", {{"steps", {{{"step", 30}}, {{"measure", "frame"}}}}}}, {"result", {{"ok", true}, {"stepsRun", 2}, {"stepsTotal", 2}, {"results", Json::array()}, {"frame", "30"}}}};
        table.addCore(makeMethod("plan.run",
                                 "Runs a plan: a list of steps in order, in one request, with nothing between them, and answers with the result of each step (and the pictures of all of them) when the last is done. A step is {\"step\": frames}, {\"set\": {entity, patch}} or "
                                 "{\"<family>\": \"<method>\", \"params\": {...}} for camera (get, set, follow, clear, ray), capture (frame), measure (pixel, region, frame), trace (topics, enable, query), analyze (thumbnails, temporal, diff), assert (stable, image, "
                                 "measure, record), world (list, get, query, bounds) and session (setClock, setSeed, setInspectMode, state, hash). A step that fails (a refusal, a failed assertion) stops the plan there, or is told and the plan goes on with onFail continue. "
                                 "The engine must be paused. A long plan sends progress events and can be cancelled: it stops between steps or inside a step, and the engine is paused.",
                                 Role::Controller, planSchema(), result, Json::array({example}), {ErrorCode::NotPaused, ErrorCode::BadParams, ErrorCode::Busy, ErrorCode::Cancelled},
                                 [&runner](const Request& request, CallContext& context) {
                                     Plan plan;
                                     try {
                                         plan = parsePlan(request.params);
                                     } catch (const std::invalid_argument& error) {
                                         throw MethodError(ErrorCode::BadParams, error.what());
                                     }
                                     runner.start(std::move(plan), context.connection, context.cancelled);
                                     HandlerResult answer;
                                     answer.deferred = true; // answered by the runner when the plan is over
                                     return answer;
                                 }));
    }

} // Zoom

#pragma once

#include <functional>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace Zoom {

    // A plan is a flat list of steps that the engine runs in order, inside one request: the same methods a client calls one by one, but with nothing between them, so that the run is the same every time. A step is one object:
    //
    //   {"step": 60}                                       run 60 frames (session.step)
    //   {"set": {"entity": 3, "patch": {...}}}             world.set
    //   {"camera": "set", "params": {...}}                 camera.get, set, follow, clear or ray
    //   {"capture": "frame", "params": {...}}              capture.frame
    //   {"measure": "region", "params": {...}}             measure.pixel, region or frame
    //   {"trace": "query", "params": {...}}                trace.topics, enable or query
    //   {"analyze": "temporal", "params": {...}}           analyze.thumbnails, temporal or diff
    //   {"assert": "stable", "params": {...}}              assert.stable, image, measure or record
    //   {"world": "query", "params": {...}}                world.list, get, query or bounds
    //   {"session": "setClock", "params": {...}}           session.setClock, setSeed, setInspectMode, state or hash
    //
    // A plan is data: a JSON file in the repository, versioned with the code (tools/plans/).
    inline constexpr size_t maxPlanSteps = 256;

    struct PlanStep {
        std::string method;          // the method it calls, such as "capture.frame" or "session.step"
        nlohmann::json params;
        std::string label;           // how it is told in the results: the family and the method, such as "capture.frame"
        // A step that is work of the engine's own and not a call of a method (what capture.sheet takes a picture with): when set, `method` is empty. It runs on the engine's thread, may throw MethodError, and gives the result of the step.
        std::function<nlohmann::json()> native;
    };

    struct Plan {
        bool stopOnFail{true};
        std::vector<PlanStep> steps;
    };

    // The methods a step of a family may call (the names after the family: "frame", "pixel", ...). A plan can only call these; nothing that ends the engine, lets it run by itself or changes who controls it.
    [[nodiscard]] const std::vector<std::string>& planMethods();

    // Reads the params of plan.run into a plan. Throws std::invalid_argument saying which step (counted from 0) is wrong and why.
    [[nodiscard]] Plan parsePlan(const nlohmann::json& params);

    // The schema of the params of plan.run (the steps are checked more closely by parsePlan, which says which step is wrong).
    [[nodiscard]] nlohmann::json planSchema();

} // Zoom

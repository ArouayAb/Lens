#include "zoom/server/plan/Plan.hpp"

#include <algorithm>

namespace Zoom {

    namespace {

        using Json = nlohmann::json;

        // The families of steps, and the methods each may call.
        struct Family {
            const char* name;
            std::vector<const char*> methods;
        };
        const std::vector<Family>& families()
        {
            static const std::vector<Family> all = {{"camera", {"get", "set", "follow", "clear", "ray"}},     {"capture", {"frame"}},          {"measure", {"pixel", "region", "frame"}},
                                                    {"trace", {"topics", "enable", "query"}},                 {"analyze", {"thumbnails", "temporal", "diff"}}, {"assert", {"stable", "image", "measure", "record"}},
                                                    {"world", {"list", "get", "query", "bounds"}},            {"session", {"setClock", "setSeed", "setInspectMode", "state", "hash"}}};
            return all;
        }

        std::string stepError(size_t index, const std::string& what) { return "step " + std::to_string(index) + ": " + what; }

        PlanStep parseStep(const Json& step, size_t index)
        {
            if (!step.is_object()) throw std::invalid_argument(stepError(index, "a step is an object, such as {\"step\": 60}"));
            for (const auto& [key, value] : step.items()) {
                static_cast<void>(value);
                if (key != "params" && key != "step" && key != "set" && std::none_of(families().begin(), families().end(), [&](const Family& f) { return key == f.name; })) {
                    throw std::invalid_argument(stepError(index, "'" + key + "' is not a step: use step, set, camera, capture, measure, trace, analyze, assert, world or session"));
                }
            }
            const bool isFrames = step.contains("step");
            const bool isSet = step.contains("set");
            size_t kinds = (isFrames ? 1u : 0u) + (isSet ? 1u : 0u);
            const Family* family = nullptr;
            for (const Family& candidate : families()) {
                if (step.contains(candidate.name)) {
                    ++kinds;
                    family = &candidate;
                }
            }
            if (kinds != 1) throw std::invalid_argument(stepError(index, "a step does exactly one thing: step, set, or one family (camera, capture, measure, trace, analyze, assert, world, session)"));
            if (isFrames) {
                if (!step["step"].is_number_unsigned() || step["step"].get<uint64_t>() == 0) throw std::invalid_argument(stepError(index, "step needs a number of frames, 1 or more"));
                if (step.size() != 1) throw std::invalid_argument(stepError(index, "a {step: frames} has nothing else in it"));
                return {"session.step", {{"frames", step["step"]}}, "step", {}};
            }
            if (isSet) {
                if (!step["set"].is_object() || step.size() != 1) throw std::invalid_argument(stepError(index, "set is the params of world.set: {\"set\": {\"entity\": 3, \"patch\": {...}}}"));
                return {"world.set", step["set"], "set", {}};
            }
            if (!step[family->name].is_string()) throw std::invalid_argument(stepError(index, std::string(family->name) + " names the method: {\"" + family->name + "\": \"" + family->methods.front() + "\", \"params\": {...}}"));
            const std::string suffix = step[family->name].get<std::string>();
            if (std::none_of(family->methods.begin(), family->methods.end(), [&](const char* method) { return suffix == method; })) {
                std::string choices;
                for (const char* method : family->methods) choices += (choices.empty() ? "" : ", ") + std::string(method);
                throw std::invalid_argument(stepError(index, std::string(family->name) + " '" + suffix + "' is not allowed in a plan (use " + choices + ")"));
            }
            const Json params = step.value("params", Json::object());
            if (!params.is_object()) throw std::invalid_argument(stepError(index, "params must be an object"));
            const std::string method = std::string(family->name) + "." + suffix;
            return {method, params, method, {}};
        }

    } // namespace

    const std::vector<std::string>& planMethods()
    {
        static const std::vector<std::string> all = [] {
            std::vector<std::string> names = {"session.step", "world.set"};
            for (const Family& family : families()) {
                for (const char* method : family.methods) names.push_back(std::string(family.name) + "." + method);
            }
            return names;
        }();
        return all;
    }

    Plan parsePlan(const Json& params)
    {
        Plan plan;
        const std::string onFail = params.value("onFail", std::string("stop"));
        if (onFail != "stop" && onFail != "continue") throw std::invalid_argument("onFail is stop or continue");
        plan.stopOnFail = onFail == "stop";
        if (!params.contains("steps") || !params["steps"].is_array() || params["steps"].empty()) throw std::invalid_argument("a plan needs steps: a list of at least one");
        if (params["steps"].size() > maxPlanSteps) throw std::invalid_argument("a plan has at most " + std::to_string(maxPlanSteps) + " steps: split it in two");
        for (size_t i = 0; i < params["steps"].size(); ++i) plan.steps.push_back(parseStep(params["steps"][i], i));
        return plan;
    }

    Json planSchema()
    {
        return {{"type", "object"}, {"required", {"steps"}}, {"additionalProperties", false},
                {"properties", {{"steps", {{"type", "array"}, {"minItems", 1}, {"maxItems", maxPlanSteps}, {"items", {{"type", "object"}}}, {"description", "the steps, in order (see the description of the method)"}}},
                                {"about", {{"type", "string"}, {"maxLength", 2000}, {"description", "a note for the person who reads the plan: what it is for (ignored)"}}},
                                {"onFail", {{"enum", {"stop", "continue"}}, {"description", "what a failing step does: stop the plan there (default), or go on to the next step"}}}}}};
    }

} // Zoom

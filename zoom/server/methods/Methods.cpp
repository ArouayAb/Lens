#include "zoom/server/methods/Methods.hpp"

namespace Zoom {

    Method makeMethod(const char* name, const char* summary, Role role, nlohmann::json params, nlohmann::json result, nlohmann::json examples, std::vector<ErrorCode> errors, Handler handler)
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

    nlohmann::json describeMethod(const MethodInfo& info)
    {
        nlohmann::json errors = nlohmann::json::array();
        for (const ErrorCode code : info.errors) errors.push_back(errorName(code));
        nlohmann::json description = {{"name", info.name}, {"since", info.since}, {"summary", info.summary}, {"role", roleName(info.role)}, {"params", info.paramsSchema}, {"result", info.resultSchema}, {"errors", errors}, {"examples", info.examples}};
        if (info.deprecated) description["deprecated"] = true;
        return description;
    }

} // Zoom

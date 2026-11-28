#include "inspect/methods/Methods.hpp"

namespace Lens::Internal::Inspect {

    nlohmann::json describeMethod(const MethodInfo& info)
    {
        nlohmann::json errors = nlohmann::json::array();
        for (const ErrorCode code : info.errors) errors.push_back(errorName(code));
        nlohmann::json description = {{"name", info.name}, {"since", info.since}, {"summary", info.summary}, {"role", roleName(info.role)}, {"params", info.paramsSchema}, {"result", info.resultSchema}, {"errors", errors}, {"examples", info.examples}};
        if (info.deprecated) description["deprecated"] = true;
        return description;
    }

} // Lens::Internal::Inspect

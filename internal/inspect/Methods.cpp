#include "inspect/Methods.hpp"

#include <stdexcept>

namespace Lens::Internal::Inspect {

    void SimpleMethodTable::add(Method method)
    {
        if (method.info.name.empty()) throw std::invalid_argument("a method needs a name");
        const std::string name = method.info.name;
        if (!methods_.emplace(name, std::move(method)).second) throw std::invalid_argument("the method " + name + " is already there");
    }

    const Method* SimpleMethodTable::find(std::string_view name) const
    {
        const auto found = methods_.find(name);
        return found == methods_.end() ? nullptr : &found->second;
    }

    std::vector<const Method*> SimpleMethodTable::list() const
    {
        std::vector<const Method*> all;
        all.reserve(methods_.size());
        for (const auto& [name, method] : methods_) all.push_back(&method);
        return all;
    }

    nlohmann::json describeMethod(const MethodInfo& info)
    {
        nlohmann::json errors = nlohmann::json::array();
        for (const ErrorCode code : info.errors) errors.push_back(errorName(code));
        nlohmann::json description = {{"name", info.name}, {"since", info.since}, {"role", roleName(info.role)}, {"params", info.paramsSchema}, {"result", info.resultSchema}, {"errors", errors}, {"examples", info.examples}};
        if (info.deprecated) description["deprecated"] = true;
        return description;
    }

} // Lens::Internal::Inspect

#include <lens/engine/Script.hpp>

namespace Lens::Engine {

    double ScriptParams::number(const std::string& name, double fallback) const
    {
        const auto found = values_.find(name);
        if (found != values_.end()) {
            if (const double* value = std::get_if<double>(&found->second)) return *value;
        }
        return fallback;
    }

    glm::vec3 ScriptParams::vec3(const std::string& name, const glm::vec3& fallback) const
    {
        const auto found = values_.find(name);
        if (found != values_.end()) {
            if (const glm::vec3* value = std::get_if<glm::vec3>(&found->second)) return *value;
        }
        return fallback;
    }

    std::string ScriptParams::text(const std::string& name, const std::string& fallback) const
    {
        const auto found = values_.find(name);
        if (found != values_.end()) {
            if (const std::string* value = std::get_if<std::string>(&found->second)) return *value;
        }
        return fallback;
    }

} // Lens::Engine

#pragma once

#include <lens/Script.hpp>
#include "util/Log.hpp"
#include <map>
#include <string>
#include <variant>
#include <vector>

namespace Lens::Internal {

    class SceneImpl;
    class AssetsImpl;

    // The settings of a script, held in a map. This is the implementation behind the ScriptParams interface.
    class ParamsImpl final : public ScriptParams {
    public:
        void set(const std::string& name, double value) { values_[name] = value; }
        void set(const std::string& name, const Vec3& value) { values_[name] = value; }
        void set(const std::string& name, const std::string& value) { values_[name] = value; }

        double number(const char* name, double fallback) const override;
        Vec3 vec3(const char* name, const Vec3& fallback) const override;
        const char* text(const char* name, const char* fallback) const override;

    private:
        std::map<std::string, std::variant<double, Vec3, std::string>> values_;
    };

    // Knows how to create scripts by name. Scene files say "Spin"; the registry turns that into a Spin object.
    class ScriptRegistryImpl {
    public:
        void add(const std::string& name, ScriptFactory factory, void* userData);
        [[nodiscard]] bool has(const std::string& name) const { return entries_.contains(name); }
        [[nodiscard]] std::vector<std::string> names() const;

        // Throws std::out_of_range, listing the known names, if there is no script with that name.
        [[nodiscard]] Script* create(const std::string& name, const ScriptParams& params) const;

    private:
        struct Entry {
            ScriptFactory factory;
            void* userData;
        };
        std::map<std::string, Entry> entries_;
    };

    // Adds the scripts that come with the engine: Spin, Orbit, FlyCamera.
    void registerBuiltinScripts(ScriptRegistryImpl& registry);

    // Runs the scripts of every entity: onStart the first time, onUpdate every time. Scripts may create and
    // destroy entities (including their own, through destroyLater) and attach more scripts while they run.
    void updateScripts(SceneImpl& scene, AssetsImpl& assets, const Input& input, double deltaTime, double time);

} // Lens::Internal

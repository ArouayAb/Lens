#pragma once

#include <functional>
#include <lens/engine/Script.hpp>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace Lens::Engine {

    // Knows how to create scripts by name. Scene files say "Spin"; the registry turns that into a Spin object.
    // Plugins add their own scripts here, so scenes can use them without the engine knowing about them.
    class ScriptRegistry {
    public:
        using Factory = std::function<std::unique_ptr<Script>(const ScriptParams&)>;

        void add(const std::string& name, Factory factory);

        // For scripts that read their settings in a constructor taking ScriptParams.
        template<typename T>
        void add(const std::string& name)
        {
            add(name, [](const ScriptParams& params) { return std::make_unique<T>(params); });
        }

        [[nodiscard]] bool has(const std::string& name) const { return factories_.contains(name); }
        [[nodiscard]] std::vector<std::string> names() const;

        // Throws std::out_of_range, listing the known names, if there is no script with that name.
        [[nodiscard]] std::unique_ptr<Script> create(const std::string& name, const ScriptParams& params = {}) const;

    private:
        std::map<std::string, Factory> factories_;
    };

    // Adds the scripts that come with the engine: Spin, Orbit, FlyCamera.
    void registerBuiltinScripts(ScriptRegistry& registry);

    // Runs the scripts of every entity: onStart the first time, onUpdate every time. Scripts may create and
    // destroy entities (including their own) and attach more scripts while they run.
    void updateScripts(Scene& scene, Assets& assets, const Platform::Input& input, double deltaTime, double time);

} // Lens::Engine

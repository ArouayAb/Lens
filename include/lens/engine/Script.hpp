#pragma once

#include <glm/glm.hpp>
#include <lens/engine/Assets.hpp>
#include <lens/engine/Scene.hpp>
#include <lens/platform/Input.hpp>
#include <map>
#include <memory>
#include <string>
#include <variant>
#include <vector>

namespace Lens::Engine {

    // Settings for a script, as written in a scene file: {"type": "Spin", "speed": 90, "axis": [0, 1, 0]}.
    // A script reads what it needs and falls back to a default for anything missing.
    class ScriptParams {
    public:
        void set(const std::string& name, double value) { values_[name] = value; }
        void set(const std::string& name, const glm::vec3& value) { values_[name] = value; }
        void set(const std::string& name, const std::string& value) { values_[name] = value; }

        [[nodiscard]] double number(const std::string& name, double fallback) const;
        [[nodiscard]] glm::vec3 vec3(const std::string& name, const glm::vec3& fallback) const;
        [[nodiscard]] std::string text(const std::string& name, const std::string& fallback) const;

    private:
        std::map<std::string, std::variant<double, glm::vec3, std::string>> values_;
    };

    // What a script can see and change while it runs.
    struct ScriptContext {
        Scene& scene;
        Assets& assets;
        const Platform::Input& input;
        Entity self;       // the entity this script is attached to
        double deltaTime;  // seconds since the previous frame
        double time;       // seconds since the program started

        // The entity's own transform: write to it to move, turn or scale the entity.
        [[nodiscard]] Transform& transform() const { return scene.get<Transform>(self); }
    };

    // The base class of game logic. Write a class that derives from it, override what you need, and register it
    // by name (see ScriptRegistry) so scenes can attach it to entities.
    //
    //     class Spin : public Script {
    //         void onUpdate(ScriptContext& context) override { context.transform().rotation = ...; }
    //     };
    class Script {
    public:
        virtual ~Script() = default;

        // Called once, on the first frame after the script was attached, before its first onUpdate.
        virtual void onStart(ScriptContext& /*context*/) {}
        // Called every frame.
        virtual void onUpdate(ScriptContext& /*context*/) {}
    };

    // The component that holds an entity's scripts. Entities can have several. Move-only: scripts are unique.
    struct Scripts {
        Scripts() = default;
        Scripts(const Scripts&) = delete;
        Scripts& operator=(const Scripts&) = delete;
        Scripts(Scripts&&) noexcept = default;
        Scripts& operator=(Scripts&&) noexcept = default;

        struct Entry {
            std::string type; // the registered name, kept for tools that list an entity's scripts
            std::unique_ptr<Script> script;
        };
        std::vector<Entry> entries;
        size_t started{0}; // the first `started` entries have had onStart called
    };

    // Attaches a script to an entity (adding the Scripts component if needed).
    inline void attachScript(Scene& scene, Entity entity, std::string type, std::unique_ptr<Script> script)
    {
        if (!scene.has<Scripts>(entity)) {
            scene.add<Scripts>(entity);
        }
        scene.get<Scripts>(entity).entries.push_back({std::move(type), std::move(script)});
    }

} // Lens::Engine

#pragma once

#include <lens/Components.hpp>
#include <lens/Handles.hpp>
#include <lens/Input.hpp>

namespace Lens {

    class Scene;
    class Assets;

    // The settings of a script as written in a scene file: { "type": "Spin", "speed": 90, "axis": [0, 1, 0] }.
    // A script reads what it needs and falls back to a default for anything missing.
    class ScriptParams {
    public:
        [[nodiscard]] virtual double number(const char* name, double fallback) const = 0;
        [[nodiscard]] virtual Vec3 vec3(const char* name, const Vec3& fallback) const = 0;
        [[nodiscard]] virtual const char* text(const char* name, const char* fallback) const = 0;

    protected:
        ~ScriptParams() = default;
    };

    // What a script can see and change while it runs.
    struct ScriptContext {
        Scene& scene;
        Assets& assets;
        const Input& input;
        Entity self;      // the entity this script is attached to
        double deltaTime; // seconds since the previous frame
        double time;      // seconds since the engine started

        // The entity's own transform: write to it to move, turn or scale the entity.
        // The reference is valid until entities are created or destroyed.
        [[nodiscard]] inline Transform& transform() const; // defined in Scene.hpp
    };

    // The base class of game logic. Derive from it, override what you need, and attach it to an entity with
    // Scene::addScript<YourScript>(entity). The engine takes ownership and calls onStart once, then onUpdate every frame.
    //
    //     class Spin : public Lens::Script {
    //         void onUpdate(Lens::ScriptContext& c) override { c.transform().rotation = ...; }
    //     };
    class Script {
    public:
        virtual ~Script() = default;

        // Called once, on the first frame after the script was attached, before its first onUpdate.
        virtual void onStart(ScriptContext& /*context*/) {}
        // Called every frame.
        virtual void onUpdate(ScriptContext& /*context*/) {}

        // The engine calls this to delete the script. It is defined here, in the header, so it runs inside the module
        // that created the script and memory is freed by the module that allocated it.
        virtual void destroy() { delete this; }
    };

    // Creates a script from the settings of a scene file. Register one with Engine::registerScript.
    using ScriptFactory = Script* (*)(const ScriptParams& params, void* userData);

} // Lens

#include <lens/Scene.hpp>

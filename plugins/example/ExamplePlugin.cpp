// An example plugin: it adds a new script, "Wobble", and logs a line once per second.
//
// Build it as a shared library (see the CMake file at the end of the repository's top-level CMakeLists.txt), load it
// with `lens --plugin path/to/example_plugin.so`, and use the script in a scene file:
//
//     { "name": "Jelly", "mesh": "cube", "scripts": [ { "type": "Wobble", "amount": 0.3, "speed": 4 } ] }
#include <cmath>
#include <iostream>
#include <lens/engine/Plugin.hpp>

namespace {

    using namespace Lens::Engine;

    // Makes the entity squash and stretch like jelly, around its original size.
    class Wobble final : public Script {
    public:
        explicit Wobble(const ScriptParams& params) :
            amount_(static_cast<float>(params.number("amount", 0.2))),
            speed_(static_cast<float>(params.number("speed", 3.0)))
        {
        }

        void onStart(ScriptContext& context) override { original_ = context.transform().scale; }

        void onUpdate(ScriptContext& context) override
        {
            const float wave = std::sin(speed_ * static_cast<float>(context.time));
            // Stretch up while squashing sideways, so the volume stays about the same.
            context.transform().scale = original_ * glm::vec3(1.0f - amount_ * wave * 0.5f, 1.0f + amount_ * wave, 1.0f - amount_ * wave * 0.5f);
        }

    private:
        float amount_;
        float speed_;
        glm::vec3 original_{1.0f};
    };

    class ExamplePlugin final : public Plugin {
    public:
        [[nodiscard]] const char* name() const override { return "ExamplePlugin"; }

        void onLoad(PluginContext& context) override
        {
            context.scripts.add<Wobble>("Wobble");
        }

        void onUpdate(const UpdateContext& context) override
        {
            // Plugins run every frame: here, a once-a-second report of how many entities exist.
            if (context.time - lastReport_ >= 1.0) {
                lastReport_ = context.time;
                std::clog << "[ExamplePlugin] " << context.scene.entityCount() << " entities\n";
            }
        }

    private:
        double lastReport_{0.0};
    };

} // namespace

LENS_PLUGIN(ExamplePlugin)

#pragma once

#include <lens/engine/Assets.hpp>
#include <lens/engine/Scene.hpp>
#include <lens/engine/ScriptRegistry.hpp>
#include <lens/engine/UpdateContext.hpp>

#if defined(_WIN32)
#define LENS_PLUGIN_EXPORT __declspec(dllexport)
#else
#define LENS_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif

namespace Lens::Engine {

    // What a plugin can reach when it is loaded.
    struct PluginContext {
        ScriptRegistry& scripts; // add new script types here
        Assets& assets;          // add meshes and materials here
        Scene& scene;
    };

    // Extra code loaded into the engine from a shared library, without recompiling the engine. A plugin
    // typically registers scripts, but it can also create entities and run code every frame.
    //
    //     class MyPlugin : public Lens::Engine::Plugin {
    //         const char* name() const override { return "MyPlugin"; }
    //         void onLoad(Lens::Engine::PluginContext& context) override { context.scripts.add<MyScript>("MyScript"); }
    //     };
    //     LENS_PLUGIN(MyPlugin)
    //
    // The plugin must be built with the same compiler and settings as the engine (the CMake file of the
    // example plugin shows how): classes cross the library boundary as C++ objects, not through a stable C API.
    //
    // Unloading rule: the library's code must still exist while anything it created is destroyed. Declare the
    // PluginManager before the ScriptRegistry and the Scene, so they are destroyed first (Application does this).
    class Plugin {
    public:
        virtual ~Plugin() = default;

        [[nodiscard]] virtual const char* name() const = 0;
        virtual void onLoad(PluginContext& context) = 0;
        // Every frame, after the scripts have run.
        virtual void onUpdate(const UpdateContext& /*context*/) {}
        // Just before the library is unloaded.
        virtual void onUnload() {}
    };

} // Lens::Engine

// Put this once in the plugin's source file, with the plugin class as the argument. It exports the two functions
// the engine looks for. The plugin object is created and destroyed by the plugin's own code.
#define LENS_PLUGIN(PluginType)                                                                          \
    extern "C" LENS_PLUGIN_EXPORT Lens::Engine::Plugin* lens_create_plugin() { return new PluginType(); }  \
    extern "C" LENS_PLUGIN_EXPORT void lens_destroy_plugin(Lens::Engine::Plugin* plugin) { delete plugin; }

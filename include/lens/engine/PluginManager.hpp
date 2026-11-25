#pragma once

#include <filesystem>
#include <lens/common/Immovable.hpp>
#include <lens/engine/Plugin.hpp>
#include <vector>

namespace Lens::Engine {

    // Loads plugin libraries and keeps them alive. It must outlive everything the plugins created: the scripts in
    // a scene and the factories in a script registry hold code that lives inside the library. Declare it before
    // the registry and the scene, so they are destroyed first and no code is unloaded while it is still in use.
    class PluginManager : Immovable {
    public:
        PluginManager() = default;
        ~PluginManager();

        // Loads the shared library, creates its plugin and calls onLoad. Throws std::runtime_error with the
        // loader's message if the file is missing or is not a Lens plugin.
        Plugin& load(const std::filesystem::path& library, PluginContext& context);

        void update(const UpdateContext& context);

        [[nodiscard]] size_t count() const noexcept { return plugins_.size(); }

    private:
        using DestroyFunction = void (*)(Plugin*);

        struct Loaded {
            void* library;
            Plugin* plugin;
            DestroyFunction destroy;
        };
        std::vector<Loaded> plugins_;
    };

} // Lens::Engine

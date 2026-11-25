#include <lens/engine/PluginManager.hpp>

#include <stdexcept>
#include <string>

#if defined(_WIN32)
#error "Plugin loading is only implemented for macOS and Linux so far (LoadLibrary is the Windows equivalent of dlopen)."
#else
#include <dlfcn.h>
#endif

namespace Lens::Engine {

    PluginManager::~PluginManager()
    {
        // Newest first, the reverse of loading.
        for (auto loaded = plugins_.rbegin(); loaded != plugins_.rend(); ++loaded) {
            loaded->plugin->onUnload();
            loaded->destroy(loaded->plugin); // the plugin's own code deletes it
            dlclose(loaded->library);
        }
    }

    Plugin& PluginManager::load(const std::filesystem::path& library, PluginContext& context)
    {
        void* handle = dlopen(library.c_str(), RTLD_NOW | RTLD_LOCAL);
        if (handle == nullptr) {
            throw std::runtime_error("Cannot load plugin " + library.string() + ": " + dlerror());
        }

        using CreateFunction = Plugin* (*)();
        const auto create = reinterpret_cast<CreateFunction>(dlsym(handle, "lens_create_plugin"));
        const auto destroy = reinterpret_cast<DestroyFunction>(dlsym(handle, "lens_destroy_plugin"));
        if (create == nullptr || destroy == nullptr) {
            dlclose(handle);
            throw std::runtime_error(library.string() + " is not a Lens plugin (lens_create_plugin / lens_destroy_plugin not found)");
        }

        Plugin* plugin = create();
        try {
            plugin->onLoad(context);
        } catch (...) {
            destroy(plugin);
            dlclose(handle);
            throw;
        }
        plugins_.push_back({handle, plugin, destroy});
        return *plugin;
    }

    void PluginManager::update(const UpdateContext& context)
    {
        for (const Loaded& loaded : plugins_) {
            loaded.plugin->onUpdate(context);
        }
    }

} // Lens::Engine

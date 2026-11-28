#include "engine/app/ProjectConfig.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include "engine/common/EnumNames.hpp"
#include "engine/settings/SettingsImpl.hpp"
#include "util/files/JsonFile.hpp"

namespace Lens::Internal {

    namespace {

        using Json = nlohmann::json;

        struct Fail {
            std::filesystem::path file;
            [[noreturn]] void operator()(const std::string& problem) const
            {
                throw std::runtime_error("Project file " + file.string() + ": " + problem);
            }
        };

        // Only these keys may be in an object; anything else is a typo.
        void allowOnly(const Json& object, const std::string& where, std::initializer_list<const char*> keys, const Fail& fail)
        {
            for (const auto& [key, value] : object.items()) {
                bool known = false;
                for (const char* allowed : keys) known = known || key == allowed;
                if (!known) fail("unknown key '" + (where.empty() ? key : where + "." + key) + "'");
            }
        }

        std::string text(const Json& object, const char* key, const Fail& fail)
        {
            if (!object[key].is_string()) fail(std::string("'") + key + "' must be a text");
            return object[key].get<std::string>();
        }

        bool boolean(const Json& object, const char* key, const Fail& fail)
        {
            if (!object[key].is_boolean()) fail(std::string("'") + key + "' must be true or false");
            return object[key].get<bool>();
        }

    } // namespace

    ProjectConfig loadProjectConfig(const std::filesystem::path& file)
    {
        const Fail fail{file};
        const Json root = readJsonFile(file, fail);
        allowOnly(root, "", {"title", "startupScene", "settingsFile", "window", "device", "settings"}, fail);

        ProjectConfig config;
        config.directory = std::filesystem::absolute(file).parent_path();
        if (root.contains("title")) config.title = text(root, "title", fail);
        if (root.contains("startupScene")) config.startupScene = (config.directory / text(root, "startupScene", fail)).lexically_normal();
        if (root.contains("settingsFile")) config.settingsFile = text(root, "settingsFile", fail);
        if (root.contains("window")) {
            const Json& window = root["window"];
            if (!window.is_object()) fail("'window' must be an object");
            allowOnly(window, "window", {"resizable"}, fail);
            if (window.contains("resizable")) config.resizable = boolean(window, "resizable", fail);
        }
        if (root.contains("device")) {
            const Json& device = root["device"];
            if (!device.is_object()) fail("'device' must be an object");
            allowOnly(device, "device", {"backend", "validation"}, fail);
            if (device.contains("backend")) {
                config.backend = text(device, "backend", fail);
                if (!valueOf<Backend>(config.backend)) fail("device.backend must be " + choicesOf<Backend>(true));
            }
            if (device.contains("validation")) config.validation = boolean(device, "validation", fail);
        }
        if (root.contains("settings")) {
            if (!root["settings"].is_object()) fail("'settings' must be an object");
            applySettingsJson(root["settings"], config.settings);
        }
        return config;
    }

    std::optional<std::filesystem::path> findProjectFile(const std::string& requested, const std::filesystem::path& programDirectory,
                                                         const std::filesystem::path& defaultProject)
    {
        namespace fs = std::filesystem;
        if (!requested.empty()) {
            if (!fs::is_regular_file(requested)) throw std::runtime_error("Project file " + requested + " does not exist");
            return std::optional<fs::path>(requested);
        }
        for (const fs::path& folder : {programDirectory, fs::current_path()}) {
            const fs::path candidate = folder / "lens.json";
            if (!folder.empty() && fs::is_regular_file(candidate)) return std::optional<fs::path>(candidate);
        }
        if (!defaultProject.empty() && fs::is_regular_file(defaultProject)) return std::optional<fs::path>(defaultProject);
        return std::optional<fs::path>();
    }

} // Lens::Internal

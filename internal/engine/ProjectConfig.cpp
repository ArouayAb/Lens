#include "engine/ProjectConfig.hpp"
#include "util/Log.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include "engine/SettingsImpl.hpp"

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
            LENS_LOG_BEGIN(debug, "allowOnly", where);
            for (const auto& [key, value] : object.items()) {
                bool known = false;
                for (const char* allowed : keys) known = known || key == allowed;
                if (!known) fail("unknown key '" + (where.empty() ? key : where + "." + key) + "'");
            }
            LENS_LOG_END(debug, "allowOnly");
        }

        std::string text(const Json& object, const char* key, const Fail& fail)
        {
            LENS_LOG_BEGIN(debug, "text", key);
            if (!object[key].is_string()) fail(std::string("'") + key + "' must be a text");
            LENS_RETURN(debug, "text", object[key].get<std::string>());
        }

        bool boolean(const Json& object, const char* key, const Fail& fail)
        {
            LENS_LOG_BEGIN(debug, "boolean", key);
            if (!object[key].is_boolean()) fail(std::string("'") + key + "' must be true or false");
            LENS_RETURN(debug, "boolean", object[key].get<bool>());
        }

    } // namespace

    ProjectConfig loadProjectConfig(const std::filesystem::path& file)
    {
        LENS_LOG_BEGIN(info, "loadProjectConfig", file);
        const Fail fail{file};
        std::ifstream stream(file);
        if (!stream) fail("cannot be opened");
        Json root;
        try {
            root = Json::parse(stream, nullptr, true, /*ignore_comments=*/true);
        } catch (const Json::parse_error& error) {
            fail(std::string("is not valid JSON (") + error.what() + ")");
        }
        if (!root.is_object()) fail("must contain a JSON object");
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
                if (config.backend != "auto" && config.backend != "vulkan" && config.backend != "null") fail("device.backend must be \"auto\", \"vulkan\" or \"null\"");
            }
            if (device.contains("validation")) config.validation = boolean(device, "validation", fail);
        }
        if (root.contains("settings")) {
            if (!root["settings"].is_object()) fail("'settings' must be an object");
            applySettingsJson(root["settings"], config.settings);
        }
        LENS_RETURN(info, "loadProjectConfig", config);
    }

    std::optional<std::filesystem::path> findProjectFile(const std::string& requested, const std::filesystem::path& programDirectory,
                                                         const std::filesystem::path& defaultProject)
    {
        LENS_LOG_BEGIN(info, "findProjectFile", requested, programDirectory, defaultProject);
        namespace fs = std::filesystem;
        if (!requested.empty()) {
            if (!fs::is_regular_file(requested)) throw std::runtime_error("Project file " + requested + " does not exist");
            LENS_RETURN(info, "findProjectFile", std::optional<fs::path>(requested));
        }
        for (const fs::path& folder : {programDirectory, fs::current_path()}) {
            const fs::path candidate = folder / "lens.json";
            if (!folder.empty() && fs::is_regular_file(candidate)) LENS_RETURN(info, "findProjectFile", std::optional<fs::path>(candidate));
        }
        if (!defaultProject.empty() && fs::is_regular_file(defaultProject)) LENS_RETURN(info, "findProjectFile", std::optional<fs::path>(defaultProject));
        LENS_RETURN(info, "findProjectFile", std::optional<fs::path>());
    }

} // Lens::Internal

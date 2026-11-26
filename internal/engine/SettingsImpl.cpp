#include "engine/SettingsImpl.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <optional>
#include "engine/EnumNames.hpp"
#include "platform/KeyNames.hpp"
#include "util/Errors.hpp"
#include "util/JsonFile.hpp"

namespace Lens::Internal {

    namespace {

        using Json = nlohmann::json;

        // Reads an enumeration written as one of its names. Changes `value` only if the JSON has a usable entry for `key`: anything else keeps what was there.
        template<typename Enum>
        void readEnum(const Json& object, const char* key, Enum& value)
        {
            if (!object.contains(key) || !object[key].is_string()) return;
            if (const std::optional<Enum> found = valueOf<Enum>(object[key].get<std::string>())) value = *found;
        }

        void readBool(const Json& object, const char* key, bool& value)
        {
            if (object.contains(key) && object[key].is_boolean()) value = object[key].get<bool>();
        }

        void readFloat(const Json& object, const char* key, float& value)
        {
            if (object.contains(key) && object[key].is_number()) value = object[key].get<float>();
        }

        void readInt(const Json& object, const char* key, int& value)
        {
            if (object.contains(key) && object[key].is_number_integer()) value = object[key].get<int>();
        }

        void readSize(const Json& object, const char* key, SizeI& value)
        {
            if (!object.contains(key)) return;
            const Json& entry = object[key];
            if (entry.is_array() && entry.size() == 2 && entry[0].is_number() && entry[1].is_number()) {
                value = {entry[0].get<int>(), entry[1].get<int>()};
            }
        }

        void readKey(const Json& object, const char* key, Key& value)
        {
            if (!object.contains(key) || !object[key].is_string()) return;
            const std::string name = object[key].get<std::string>();
            const Key found = keyFromName(name);
            if (found != Key::Count || keyName(Key::Count) == name) value = found; // "none" is a valid answer
        }

    } // namespace

    EngineSettings clampSettings(const EngineSettings& wanted, const Capabilities& capabilities, bool* adjusted)
    {
        EngineSettings result = wanted;
        bool changed = false;
        const auto fix = [&](auto& value, auto limited) {
            if (value != limited) {
                value = limited;
                changed = true;
            }
        };

        // A number that is not a number becomes `fallback`; any other is limited to the range.
        const auto limit = [&](float& value, float lowest, float highest, float fallback) {
            fix(value, std::isnan(value) ? fallback : std::clamp(value, lowest, highest));
        };

        GraphicsSettings& graphics = result.graphics;
        if (!capabilities.supports(graphics.vsync)) fix(graphics.vsync, VsyncMode::On); // the one mode everything has
        if (!capabilities.supports(graphics.windowMode)) {
            // Fullscreen is not offered everywhere; borderless is what the player wants then (the whole screen).
            const bool borderless = graphics.windowMode == WindowMode::Fullscreen && capabilities.supports(WindowMode::Borderless);
            fix(graphics.windowMode, borderless ? WindowMode::Borderless : WindowMode::Windowed);
        }
        fix(graphics.windowSize.width, std::clamp(graphics.windowSize.width, minimumWindowSide, maximumWindowSide));
        fix(graphics.windowSize.height, std::clamp(graphics.windowSize.height, minimumWindowSide, maximumWindowSide));

        // Anti-aliasing: the highest supported count that is not more than wanted (3 becomes 2, 100 becomes the highest there is, 0 becomes 1).
        int msaa = 1;
        for (const int candidate : {2, 4, 8}) {
            if (candidate <= graphics.msaa && capabilities.supportsMsaa(candidate)) msaa = candidate;
        }
        fix(graphics.msaa, msaa);

        limit(graphics.anisotropy, 1.0f, std::max(capabilities.maxAnisotropy, 1.0f), 1.0f);
        limit(graphics.exposure, minimumExposure, maximumExposure, 0.0f); // in stops
        if (!isKnown(graphics.toneMapper)) fix(graphics.toneMapper, EnumNames<ToneMapper>::fallback);
        if (!isKnown(graphics.shadows)) fix(graphics.shadows, EnumNames<ShadowQuality>::fallback);

        limit(result.developer.overlayScale, minimumOverlayScale, maximumOverlayScale, 1.0f);
        if (static_cast<size_t>(result.developer.overlayKey) > static_cast<size_t>(Key::Count)) fix(result.developer.overlayKey, Key::Count);

        if (adjusted != nullptr) *adjusted = changed;
        return result;
    }

    void loadSettingsFile(const std::filesystem::path& path, EngineSettings& settings)
    {
        const Json root = readJsonFile(path, [&](const std::string& problem) {
            throw std::runtime_error("Settings file " + path.string() + " " + problem);
        });

        applySettingsJson(root, settings);
    }

    void applySettingsJson(const nlohmann::json& root, EngineSettings& settings)
    {
        if (root.contains("graphics") && root["graphics"].is_object()) {
            const Json& graphics = root["graphics"];
            readEnum(graphics, "vsync", settings.graphics.vsync);
            readEnum(graphics, "windowMode", settings.graphics.windowMode);
            readSize(graphics, "windowSize", settings.graphics.windowSize);
            readFloat(graphics, "anisotropy", settings.graphics.anisotropy);
            readInt(graphics, "msaa", settings.graphics.msaa);
            readFloat(graphics, "exposure", settings.graphics.exposure);
            readEnum(graphics, "toneMapper", settings.graphics.toneMapper);
            readBool(graphics, "hdr", settings.graphics.hdr);
            readEnum(graphics, "shadows", settings.graphics.shadows);
            readBool(graphics, "environment", settings.graphics.environment);
        }
        if (root.contains("developer") && root["developer"].is_object()) {
            const Json& developer = root["developer"];
            readBool(developer, "enabled", settings.developer.enabled);
            readBool(developer, "collectStats", settings.developer.collectStats);
            readBool(developer, "overlay", settings.developer.overlay);
            readBool(developer, "debugDraw", settings.developer.debugDraw);
            readBool(developer, "frameRateInTitle", settings.developer.frameRateInTitle);
            readKey(developer, "overlayKey", settings.developer.overlayKey);
            readFloat(developer, "overlayScale", settings.developer.overlayScale);
        }
    }

    void saveSettingsFile(const std::filesystem::path& path, const EngineSettings& settings)
    {
        Json root;
        root["version"] = settingsFileVersion;
        root["graphics"] = {
            {"vsync", nameOf(settings.graphics.vsync)},
            {"windowMode", nameOf(settings.graphics.windowMode)},
            {"windowSize", {settings.graphics.windowSize.width, settings.graphics.windowSize.height}},
            {"anisotropy", settings.graphics.anisotropy},
            {"msaa", settings.graphics.msaa},
            {"exposure", settings.graphics.exposure},
            {"toneMapper", nameOf(settings.graphics.toneMapper)},
            {"hdr", settings.graphics.hdr},
            {"shadows", nameOf(settings.graphics.shadows)},
            {"environment", settings.graphics.environment},
        };
        root["developer"] = {
            {"enabled", settings.developer.enabled},
            {"collectStats", settings.developer.collectStats},
            {"overlay", settings.developer.overlay},
            {"debugDraw", settings.developer.debugDraw},
            {"frameRateInTitle", settings.developer.frameRateInTitle},
            {"overlayKey", keyName(settings.developer.overlayKey)},
            {"overlayScale", settings.developer.overlayScale},
        };

        std::ofstream file(path);
        if (!file) {
            throw std::runtime_error("Settings file " + path.string() + " cannot be written");
        }
        file << root.dump(2) << '\n';
        if (!file) {
            throw std::runtime_error("Settings file " + path.string() + " cannot be written");
        }
    }

} // Lens::Internal

// The public functions (declared in lens/Settings.hpp). Exceptions stay inside the library.
namespace Lens {

    bool loadSettings(const char* path, EngineSettings* settings)
    {
        return Internal::guarded(false, [&] {
            if (path == nullptr || settings == nullptr) throw std::invalid_argument("loadSettings needs a path and a settings object");
            Internal::loadSettingsFile(path, *settings);
            return true;
        });
    }

    bool saveSettings(const EngineSettings& settings, const char* path)
    {
        return Internal::guarded(false, [&] {
            if (path == nullptr) throw std::invalid_argument("saveSettings needs a path");
            Internal::saveSettingsFile(path, settings);
            return true;
        });
    }

} // Lens

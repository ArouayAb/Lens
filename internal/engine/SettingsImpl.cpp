#include "engine/SettingsImpl.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include "platform/KeyNames.hpp"
#include "util/Errors.hpp"

namespace Lens::Internal {

    namespace {

        using Json = nlohmann::json;

        const char* vsyncName(VsyncMode mode)
        {
            LENS_LOG_BEGIN(debug, "vsyncName", mode);
            switch (mode) {
                case VsyncMode::Off: { LENS_LOG_END(debug, "vsyncName", "off"); return "off"; }
                case VsyncMode::On: { LENS_LOG_END(debug, "vsyncName", "on"); return "on"; }
                case VsyncMode::LowLatency: { LENS_LOG_END(debug, "vsyncName", "low-latency"); return "low-latency"; }
            }
            { LENS_LOG_END(debug, "vsyncName", "on"); return "on"; }
        }

        const char* windowModeName(WindowMode mode)
        {
            LENS_LOG_BEGIN(debug, "windowModeName", mode);
            switch (mode) {
                case WindowMode::Windowed: { LENS_LOG_END(debug, "windowModeName", "windowed"); return "windowed"; }
                case WindowMode::Borderless: { LENS_LOG_END(debug, "windowModeName", "borderless"); return "borderless"; }
                case WindowMode::Fullscreen: { LENS_LOG_END(debug, "windowModeName", "fullscreen"); return "fullscreen"; }
            }
            { LENS_LOG_END(debug, "windowModeName", "windowed"); return "windowed"; }
        }

        const char* toneMapperName(ToneMapper mapper)
        {
            LENS_LOG_BEGIN(debug, "toneMapperName", mapper);
            switch (mapper) {
                case ToneMapper::Aces: { LENS_LOG_END(debug, "toneMapperName", "aces"); return "aces"; }
                case ToneMapper::Reinhard: { LENS_LOG_END(debug, "toneMapperName", "reinhard"); return "reinhard"; }
                case ToneMapper::Neutral: { LENS_LOG_END(debug, "toneMapperName", "neutral"); return "neutral"; }
                case ToneMapper::Linear: { LENS_LOG_END(debug, "toneMapperName", "linear"); return "linear"; }
            }
            { LENS_LOG_END(debug, "toneMapperName", "aces"); return "aces"; }
        }

        const char* shadowQualityName(ShadowQuality quality)
        {
            LENS_LOG_BEGIN(debug, "shadowQualityName", quality);
            switch (quality) {
                case ShadowQuality::Off: { LENS_LOG_END(debug, "shadowQualityName", "off"); return "off"; }
                case ShadowQuality::Low: { LENS_LOG_END(debug, "shadowQualityName", "low"); return "low"; }
                case ShadowQuality::Medium: { LENS_LOG_END(debug, "shadowQualityName", "medium"); return "medium"; }
                case ShadowQuality::High: { LENS_LOG_END(debug, "shadowQualityName", "high"); return "high"; }
            }
            { LENS_LOG_END(debug, "shadowQualityName", "medium"); return "medium"; }
        }

        // Each reader changes `value` only if the JSON has a usable entry for `key`: anything else keeps what was there.
        void readVsync(const Json& object, const char* key, VsyncMode& value)
        {
            LENS_LOG_BEGIN(debug, "readVsync", object, key, value);
            if (!object.contains(key) || !object[key].is_string()) LENS_RETURN_VOID(debug, "readVsync");
            const std::string name = object[key].get<std::string>();
            if (name == "off") value = VsyncMode::Off;
            else if (name == "on") value = VsyncMode::On;
            else if (name == "low-latency") value = VsyncMode::LowLatency;
            LENS_LOG_END(debug, "readVsync");
        }

        void readWindowMode(const Json& object, const char* key, WindowMode& value)
        {
            LENS_LOG_BEGIN(debug, "readWindowMode", object, key, value);
            if (!object.contains(key) || !object[key].is_string()) LENS_RETURN_VOID(debug, "readWindowMode");
            const std::string name = object[key].get<std::string>();
            if (name == "windowed") value = WindowMode::Windowed;
            else if (name == "borderless") value = WindowMode::Borderless;
            else if (name == "fullscreen") value = WindowMode::Fullscreen;
            LENS_LOG_END(debug, "readWindowMode");
        }

        void readToneMapper(const Json& object, const char* key, ToneMapper& value)
        {
            LENS_LOG_BEGIN(debug, "readToneMapper", object, key, value);
            if (!object.contains(key) || !object[key].is_string()) LENS_RETURN_VOID(debug, "readToneMapper");
            const std::string name = object[key].get<std::string>();
            if (name == "aces") value = ToneMapper::Aces;
            else if (name == "reinhard") value = ToneMapper::Reinhard;
            else if (name == "neutral") value = ToneMapper::Neutral;
            else if (name == "linear") value = ToneMapper::Linear;
            LENS_LOG_END(debug, "readToneMapper");
        }

        void readShadowQuality(const Json& object, const char* key, ShadowQuality& value)
        {
            LENS_LOG_BEGIN(debug, "readShadowQuality", object, key, value);
            if (!object.contains(key) || !object[key].is_string()) LENS_RETURN_VOID(debug, "readShadowQuality");
            const std::string name = object[key].get<std::string>();
            if (name == "off") value = ShadowQuality::Off;
            else if (name == "low") value = ShadowQuality::Low;
            else if (name == "medium") value = ShadowQuality::Medium;
            else if (name == "high") value = ShadowQuality::High;
            LENS_LOG_END(debug, "readShadowQuality");
        }

        void readBool(const Json& object, const char* key, bool& value)
        {
            LENS_LOG_BEGIN(debug, "readBool", object, key, value);
            if (object.contains(key) && object[key].is_boolean()) value = object[key].get<bool>();
            LENS_LOG_END(debug, "readBool");
        }

        void readFloat(const Json& object, const char* key, float& value)
        {
            LENS_LOG_BEGIN(debug, "readFloat", object, key, value);
            if (object.contains(key) && object[key].is_number()) value = object[key].get<float>();
            LENS_LOG_END(debug, "readFloat");
        }

        void readInt(const Json& object, const char* key, int& value)
        {
            LENS_LOG_BEGIN(debug, "readInt", object, key, value);
            if (object.contains(key) && object[key].is_number_integer()) value = object[key].get<int>();
            LENS_LOG_END(debug, "readInt");
        }

        void readSize(const Json& object, const char* key, SizeI& value)
        {
            LENS_LOG_BEGIN(debug, "readSize", object, key, value);
            if (!object.contains(key)) LENS_RETURN_VOID(debug, "readSize");
            const Json& entry = object[key];
            if (entry.is_array() && entry.size() == 2 && entry[0].is_number() && entry[1].is_number()) {
                value = {entry[0].get<int>(), entry[1].get<int>()};
            }
            LENS_LOG_END(debug, "readSize");
        }

        void readKey(const Json& object, const char* key, Key& value)
        {
            LENS_LOG_BEGIN(debug, "readKey", object, key, value);
            if (!object.contains(key) || !object[key].is_string()) LENS_RETURN_VOID(debug, "readKey");
            const std::string name = object[key].get<std::string>();
            const Key found = keyFromName(name);
            if (found != Key::Count || keyName(Key::Count) == name) value = found; // "none" is a valid answer
            LENS_LOG_END(debug, "readKey");
        }

    } // namespace

    EngineSettings clampSettings(const EngineSettings& wanted, const Capabilities& capabilities, bool* adjusted)
    {
        LENS_LOG_BEGIN(debug, "clampSettings", wanted, capabilities, adjusted);
        EngineSettings result = wanted;
        bool changed = false;
        const auto fix = [&](auto& value, auto limited) {
            if (value != limited) {
                value = limited;
                changed = true;
            }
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

        const float highest = std::max(capabilities.maxAnisotropy, 1.0f);
        const float anisotropy = std::isnan(graphics.anisotropy) ? 1.0f : std::clamp(graphics.anisotropy, 1.0f, highest);
        if (std::isnan(graphics.anisotropy) || graphics.anisotropy != anisotropy) {
            graphics.anisotropy = anisotropy;
            changed = true;
        }

        // Exposure: in stops, from -8 to 8 (a number that is not a number is no exposure at all).
        const float exposure = std::isnan(graphics.exposure) ? 0.0f : std::clamp(graphics.exposure, minimumExposure, maximumExposure);
        if (std::isnan(graphics.exposure) || graphics.exposure != exposure) {
            graphics.exposure = exposure;
            changed = true;
        }
        if (static_cast<uint32_t>(graphics.toneMapper) > static_cast<uint32_t>(ToneMapper::Linear)) fix(graphics.toneMapper, ToneMapper::Aces);
        if (static_cast<uint32_t>(graphics.shadows) > static_cast<uint32_t>(ShadowQuality::High)) fix(graphics.shadows, ShadowQuality::Medium);

        const float overlayScale = std::isnan(result.developer.overlayScale)
                                           ? 1.0f
                                           : std::clamp(result.developer.overlayScale, minimumOverlayScale, maximumOverlayScale);
        if (std::isnan(result.developer.overlayScale) || result.developer.overlayScale != overlayScale) {
            result.developer.overlayScale = overlayScale;
            changed = true;
        }

        if (static_cast<size_t>(result.developer.overlayKey) > static_cast<size_t>(Key::Count)) fix(result.developer.overlayKey, Key::Count);

        if (adjusted != nullptr) *adjusted = changed;
        { LENS_LOG_END(debug, "clampSettings", result); return result; }
    }

    void loadSettingsFile(const std::filesystem::path& path, EngineSettings& settings)
    {
        LENS_LOG_BEGIN(info, "loadSettingsFile", path, settings);
        std::ifstream file(path);
        if (!file) {
            throw std::runtime_error("Settings file " + path.string() + " cannot be opened");
        }
        Json root;
        try {
            root = Json::parse(file, nullptr, true, /*ignore_comments=*/true);
        } catch (const Json::parse_error& error) {
            throw std::runtime_error("Settings file " + path.string() + " is not valid JSON (" + error.what() + ")");
        }
        if (!root.is_object()) {
            throw std::runtime_error("Settings file " + path.string() + " must contain a JSON object");
        }

        applySettingsJson(root, settings);
        LENS_LOG_END(info, "loadSettingsFile");
    }

    void applySettingsJson(const nlohmann::json& root, EngineSettings& settings)
    {
        LENS_LOG_BEGIN(debug, "applySettingsJson", root, settings);
        if (root.contains("graphics") && root["graphics"].is_object()) {
            const Json& graphics = root["graphics"];
            readVsync(graphics, "vsync", settings.graphics.vsync);
            readWindowMode(graphics, "windowMode", settings.graphics.windowMode);
            readSize(graphics, "windowSize", settings.graphics.windowSize);
            readFloat(graphics, "anisotropy", settings.graphics.anisotropy);
            readInt(graphics, "msaa", settings.graphics.msaa);
            readFloat(graphics, "exposure", settings.graphics.exposure);
            readToneMapper(graphics, "toneMapper", settings.graphics.toneMapper);
            readBool(graphics, "hdr", settings.graphics.hdr);
            readShadowQuality(graphics, "shadows", settings.graphics.shadows);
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
        LENS_LOG_END(debug, "applySettingsJson");
    }

    void saveSettingsFile(const std::filesystem::path& path, const EngineSettings& settings)
    {
        LENS_LOG_BEGIN(info, "saveSettingsFile", path, settings);
        Json root;
        root["version"] = settingsFileVersion;
        root["graphics"] = {
            {"vsync", vsyncName(settings.graphics.vsync)},
            {"windowMode", windowModeName(settings.graphics.windowMode)},
            {"windowSize", {settings.graphics.windowSize.width, settings.graphics.windowSize.height}},
            {"anisotropy", settings.graphics.anisotropy},
            {"msaa", settings.graphics.msaa},
            {"exposure", settings.graphics.exposure},
            {"toneMapper", toneMapperName(settings.graphics.toneMapper)},
            {"hdr", settings.graphics.hdr},
            {"shadows", shadowQualityName(settings.graphics.shadows)},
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
        LENS_LOG_END(info, "saveSettingsFile");
    }

} // Lens::Internal

// The public functions (declared in lens/Settings.hpp). Exceptions stay inside the library.
namespace Lens {

    bool loadSettings(const char* path, EngineSettings* settings)
    {
        LENS_LOG_BEGIN(debug, "loadSettings", path, settings);
        LENS_RETURN(debug, "loadSettings", Internal::guarded(false, [&] {
            if (path == nullptr || settings == nullptr) throw std::invalid_argument("loadSettings needs a path and a settings object");
            Internal::loadSettingsFile(path, *settings);
            return true;
        }));
    }

    bool saveSettings(const EngineSettings& settings, const char* path)
    {
        LENS_LOG_BEGIN(debug, "saveSettings", settings, path);
        LENS_RETURN(debug, "saveSettings", Internal::guarded(false, [&] {
            if (path == nullptr) throw std::invalid_argument("saveSettings needs a path");
            Internal::saveSettingsFile(path, settings);
            return true;
        }));
    }

} // Lens

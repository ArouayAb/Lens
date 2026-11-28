#include "engine/settings/SettingsImpl.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <tuple>
#include <optional>
#include "engine/input/ActionsImpl.hpp"
#include "engine/common/EnumNames.hpp"
#include "platform/input/KeyNames.hpp"
#include "util/diagnostics/Errors.hpp"
#include "util/files/JsonFile.hpp"

namespace Lens::Internal {

    namespace {

        using Json = nlohmann::json;

        // How each kind of setting is written in the file, and read back. A reader changes the value only if the JSON has a usable entry: anything else
        // keeps what was there, so a file may hold only some settings and old files keep working when settings are added.
        bool readValue(const Json& entry, bool& value)
        {
            if (!entry.is_boolean()) return false;
            value = entry.get<bool>();
            return true;
        }

        bool readValue(const Json& entry, int& value)
        {
            if (!entry.is_number_integer()) return false;
            value = entry.get<int>();
            return true;
        }

        bool readValue(const Json& entry, float& value)
        {
            if (!entry.is_number()) return false;
            value = entry.get<float>();
            return true;
        }

        bool readValue(const Json& entry, SizeI& value)
        {
            if (!entry.is_array() || entry.size() != 2 || !entry[0].is_number() || !entry[1].is_number()) return false;
            value = {entry[0].get<int>(), entry[1].get<int>()};
            return true;
        }

        bool readValue(const Json& entry, Key& value)
        {
            if (!entry.is_string()) return false;
            const std::string name = entry.get<std::string>();
            const Key found = keyFromName(name);
            if (found == Key::Count && name != keyName(Key::Count)) return false; // not a key, and not "none" either
            value = found;
            return true;
        }

        // An enumeration is written as one of its names (see EnumNames.hpp).
        template<typename Enum>
        requires std::is_enum_v<Enum>
        bool readValue(const Json& entry, Enum& value)
        {
            if (!entry.is_string()) return false;
            const std::optional<Enum> found = valueOf<Enum>(entry.get<std::string>());
            if (found) value = *found;
            return found.has_value();
        }

        Json writeValue(bool value) { return value; }
        Json writeValue(int value) { return value; }
        Json writeValue(float value) { return value; }
        Json writeValue(const SizeI& value) { return Json::array({value.width, value.height}); }
        Json writeValue(Key value) { return keyName(value); }
        template<typename Enum>
        requires std::is_enum_v<Enum> && (!std::is_same_v<Enum, Key>)
        Json writeValue(Enum value) { return nameOf(value); }

        // One setting of a section of the settings: its name in the file, and which member of the section holds it.
        template<typename Section, typename Value>
        struct Field {
            const char* key;
            Value Section::* member;
        };

        // Every setting that is written to the settings file and read from it, by section. This is the only list: a setting that is in it is read and
        // written, and one that is not is neither. (The limits a value is brought into are clampSettings', since they depend on what the machine can do.)
        constexpr auto graphicsFields = std::make_tuple(
            Field{"vsync", &GraphicsSettings::vsync},
            Field{"windowMode", &GraphicsSettings::windowMode},
            Field{"windowSize", &GraphicsSettings::windowSize},
            Field{"anisotropy", &GraphicsSettings::anisotropy},
            Field{"msaa", &GraphicsSettings::msaa},
            Field{"exposure", &GraphicsSettings::exposure},
            Field{"toneMapper", &GraphicsSettings::toneMapper},
            Field{"hdr", &GraphicsSettings::hdr},
            Field{"shadows", &GraphicsSettings::shadows},
            Field{"environment", &GraphicsSettings::environment},
            Field{"contrast", &GraphicsSettings::contrast},
            Field{"saturation", &GraphicsSettings::saturation},
            Field{"warmth", &GraphicsSettings::warmth},
            Field{"vignette", &GraphicsSettings::vignette},
            Field{"vignetteRadius", &GraphicsSettings::vignetteRadius},
            Field{"ssgi", &GraphicsSettings::ssgi},
            Field{"ssgiRadius", &GraphicsSettings::ssgiRadius},
            Field{"ssgiIntensity", &GraphicsSettings::ssgiIntensity},
            Field{"motionBlur", &GraphicsSettings::motionBlur},
            Field{"motionBlurStrength", &GraphicsSettings::motionBlurStrength},
            Field{"taa", &GraphicsSettings::taa},
            Field{"taaHistory", &GraphicsSettings::taaHistory},
            Field{"dof", &GraphicsSettings::dof},
            Field{"dofFocusDistance", &GraphicsSettings::dofFocusDistance},
            Field{"dofAperture", &GraphicsSettings::dofAperture},
            Field{"dofMaxBlur", &GraphicsSettings::dofMaxBlur},
            Field{"ssr", &GraphicsSettings::ssr},
            Field{"ssrDistance", &GraphicsSettings::ssrDistance},
            Field{"ssrIntensity", &GraphicsSettings::ssrIntensity},
            Field{"ssao", &GraphicsSettings::ssao},
            Field{"ssaoRadius", &GraphicsSettings::ssaoRadius},
            Field{"ssaoIntensity", &GraphicsSettings::ssaoIntensity},
            Field{"bloom", &GraphicsSettings::bloom},
            Field{"bloomIntensity", &GraphicsSettings::bloomIntensity},
            Field{"shadowCascades", &GraphicsSettings::shadowCascades},
            Field{"textureMipSkip", &GraphicsSettings::textureMipSkip},
            Field{"lodPixelError", &GraphicsSettings::lodPixelError},
            Field{"shadowDistance", &GraphicsSettings::shadowDistance},
            Field{"shadowSoftness", &GraphicsSettings::shadowSoftness},
            Field{"culling", &GraphicsSettings::culling},
            Field{"instancing", &GraphicsSettings::instancing},
            Field{"lightCulling", &GraphicsSettings::lightCulling});

        constexpr auto inputFields = std::make_tuple(
            Field{"mouseSensitivity", &InputSettings::mouseSensitivity},
            Field{"invertY", &InputSettings::invertY},
            Field{"gamepadDeadZone", &InputSettings::gamepadDeadZone});

        constexpr auto physicsFields = std::make_tuple(
            Field{"stepsPerSecond", &PhysicsSettings::stepsPerSecond},
            Field{"timeScale", &PhysicsSettings::timeScale},
            Field{"maxBodies", &PhysicsSettings::maxBodies});

        constexpr auto audioFields = std::make_tuple(
            Field{"master", &AudioSettings::master},
            Field{"music", &AudioSettings::music},
            Field{"effects", &AudioSettings::effects},
            Field{"muted", &AudioSettings::muted});

        constexpr auto performanceFields = std::make_tuple(
            Field{"threads", &PerformanceSettings::threads});

        constexpr auto developerFields = std::make_tuple(
            Field{"enabled", &DeveloperSettings::enabled},
            Field{"collectStats", &DeveloperSettings::collectStats},
            Field{"profiler", &DeveloperSettings::profiler},
            Field{"historyFrames", &DeveloperSettings::historyFrames},
            Field{"hitchMs", &DeveloperSettings::hitchMs},
            Field{"overlay", &DeveloperSettings::overlay},
            Field{"debugDraw", &DeveloperSettings::debugDraw},
            Field{"frameRateInTitle", &DeveloperSettings::frameRateInTitle},
            Field{"overlayKey", &DeveloperSettings::overlayKey},
            Field{"overlayPageKey", &DeveloperSettings::overlayPageKey},
            Field{"overlayScale", &DeveloperSettings::overlayScale});

        template<typename Section, typename Fields>
        void readSection(const Json& root, const char* name, Section& section, const Fields& fields)
        {
            if (!root.contains(name) || !root[name].is_object()) return;
            const Json& object = root[name];
            std::apply([&](const auto&... field) {
                (([&] {
                    if (object.contains(field.key)) readValue(object[field.key], section.*field.member);
                })(), ...);
            }, fields);
        }

        template<typename Section, typename Fields>
        Json writeSection(const Section& section, const Fields& fields)
        {
            Json object = Json::object();
            std::apply([&](const auto&... field) { ((object[field.key] = writeValue(section.*field.member)), ...); }, fields);
            return object;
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
        fix(graphics.shadowCascades, std::clamp(graphics.shadowCascades, 1, maximumShadowCascades));
        fix(graphics.textureMipSkip, std::clamp(graphics.textureMipSkip, 0, maximumTextureMipSkip));
        limit(graphics.lodPixelError, 0.0f, maximumLodPixelError, 1.0f);
        limit(graphics.shadowDistance, minimumShadowDistance, maximumShadowDistance, 100.0f);
        limit(graphics.shadowSoftness, 0.0f, maximumShadowSoftness, 1.0f);
        limit(graphics.bloomIntensity, 0.0f, maximumBloomIntensity, 0.2f);
        limit(graphics.contrast, minimumContrast, maximumContrast, 1.0f);
        limit(graphics.saturation, 0.0f, maximumSaturation, 1.0f);
        limit(graphics.warmth, -1.0f, 1.0f, 0.0f);
        limit(graphics.vignette, 0.0f, 1.0f, 0.0f);
        limit(graphics.vignetteRadius, 0.0f, 1.0f, 0.5f);
        limit(graphics.ssgiRadius, minimumSsgiRadius, maximumSsgiRadius, 2.0f);
        limit(graphics.ssgiIntensity, 0.0f, maximumSsgiIntensity, 1.0f);
        limit(graphics.motionBlurStrength, minimumMotionBlurStrength, maximumMotionBlurStrength, 0.5f);
        limit(graphics.taaHistory, minimumTaaHistory, maximumTaaHistory, 0.9f);
        limit(graphics.dofFocusDistance, minimumDofFocus, maximumDofFocus, 10.0f);
        limit(graphics.dofAperture, minimumDofAperture, maximumDofAperture, 2.8f);
        limit(graphics.dofMaxBlur, 1.0f, maximumDofBlur, 12.0f);
        limit(graphics.ssrDistance, minimumSsrDistance, maximumSsrDistance, 20.0f);
        limit(graphics.ssrIntensity, 0.0f, maximumSsrIntensity, 1.0f);
        limit(graphics.ssaoRadius, minimumSsaoRadius, maximumSsaoRadius, 0.5f);
        limit(graphics.ssaoIntensity, 0.0f, maximumSsaoIntensity, 1.0f);

        limit(result.input.mouseSensitivity, minimumMouseSensitivity, maximumMouseSensitivity, 1.0f);
        limit(result.input.gamepadDeadZone, 0.0f, maximumGamepadDeadZone, 0.15f);

        fix(result.physics.stepsPerSecond, std::clamp(result.physics.stepsPerSecond, minimumStepsPerSecond, maximumStepsPerSecond));
        limit(result.physics.timeScale, 0.0f, maximumTimeScale, 1.0f);
        fix(result.physics.maxBodies, std::clamp(result.physics.maxBodies, minimumBodyLimit, maximumBodyLimit));

        fix(result.performance.threads, std::clamp(result.performance.threads, 0, maximumThreads));

        limit(result.audio.master, 0.0f, 1.0f, 1.0f);
        limit(result.audio.music, 0.0f, 1.0f, 1.0f);
        limit(result.audio.effects, 0.0f, 1.0f, 1.0f);

        fix(result.developer.historyFrames, std::clamp(result.developer.historyFrames, minimumHistoryFrames, maximumHistoryFrames));
        limit(result.developer.hitchMs, 0.0f, maximumHitchMs, 0.0f);
        limit(result.developer.overlayScale, minimumOverlayScale, maximumOverlayScale, 1.0f);
        if (static_cast<size_t>(result.developer.overlayKey) > static_cast<size_t>(Key::Count)) fix(result.developer.overlayKey, Key::Count);
        if (static_cast<size_t>(result.developer.overlayPageKey) > static_cast<size_t>(Key::Count)) fix(result.developer.overlayPageKey, Key::Count);

        if (adjusted != nullptr) *adjusted = changed;
        return result;
    }

    void loadSettingsFile(const std::filesystem::path& path, EngineSettings& settings, ActionsImpl* actions)
    {
        const Json root = readJsonFile(path, [&](const std::string& problem) {
            throw std::runtime_error("Settings file " + path.string() + " " + problem);
        });

        applySettingsJson(root, settings);
        if (actions != nullptr && root.contains("input") && root["input"].is_object() && root["input"].contains("bindings")) {
            actions->applyOverrides(root["input"]["bindings"]);
        }
    }

    void applySettingsJson(const nlohmann::json& root, EngineSettings& settings)
    {
        readSection(root, "graphics", settings.graphics, graphicsFields);
        readSection(root, "input", settings.input, inputFields);
        readSection(root, "physics", settings.physics, physicsFields);
        readSection(root, "audio", settings.audio, audioFields);
        readSection(root, "performance", settings.performance, performanceFields);
        readSection(root, "developer", settings.developer, developerFields);
    }

    nlohmann::json settingsToJson(const EngineSettings& settings)
    {
        Json root;
        root["graphics"] = writeSection(settings.graphics, graphicsFields);
        root["input"] = writeSection(settings.input, inputFields);
        root["physics"] = writeSection(settings.physics, physicsFields);
        root["audio"] = writeSection(settings.audio, audioFields);
        root["performance"] = writeSection(settings.performance, performanceFields);
        root["developer"] = writeSection(settings.developer, developerFields);
        return root;
    }

    void saveSettingsFile(const std::filesystem::path& path, const EngineSettings& settings, const ActionsImpl* actions)
    {
        Json root = settingsToJson(settings);
        root["version"] = settingsFileVersion;
        if (actions != nullptr) root["input"]["bindings"] = actions->overrides();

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

// The public functions (declared in lens/app/Settings.hpp). Exceptions stay inside the library.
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

#include "SettingsKeys.hpp"

#include <format>
#include "game/World.hpp"

namespace Collector {

    namespace {

        const char* vsyncName(Lens::VsyncMode mode)
        {
            switch (mode) {
                case Lens::VsyncMode::Off: return "off";
                case Lens::VsyncMode::On: return "on";
                case Lens::VsyncMode::LowLatency: return "low latency";
            }
            return "on";
        }

        const char* toneMapperName(Lens::ToneMapper mapper)
        {
            switch (mapper) {
                case Lens::ToneMapper::Aces: return "ACES";
                case Lens::ToneMapper::Reinhard: return "Reinhard";
                case Lens::ToneMapper::Neutral: return "Neutral";
                case Lens::ToneMapper::Linear: return "linear (cut at 1)";
            }
            return "ACES";
        }

        const char* shadowQualityName(Lens::ShadowQuality quality)
        {
            switch (quality) {
                case Lens::ShadowQuality::Off: return "off";
                case Lens::ShadowQuality::Low: return "low";
                case Lens::ShadowQuality::Medium: return "medium";
                case Lens::ShadowQuality::High: return "high";
            }
            return "medium";
        }

        const char* windowModeName(Lens::WindowMode mode)
        {
            switch (mode) {
                case Lens::WindowMode::Windowed: return "windowed";
                case Lens::WindowMode::Borderless: return "borderless";
                case Lens::WindowMode::Fullscreen: return "fullscreen";
            }
            return "windowed";
        }

        // What to say after the engine adjusted a value to what the machine can do.
        std::string adjustedNote(const Lens::ApplyResult& result)
        {
            return result.adjusted ? " (adjusted to what this machine supports)" : "";
        }

    } // namespace

    float SettingsKeys::nextCeiling(float current)
    {
        if (current < 4.0f) return 4.0f;
        if (current < 16.0f) return 16.0f;
        return 1.0f;
    }

    float SettingsKeys::nextOverlayScale(float current)
    {
        for (const float step : {0.75f, 1.0f, 1.5f, 2.0f}) {
            if (step > current + 0.001f) return step;
        }
        return 0.75f;
    }

    float SettingsKeys::nextVolume(float current)
    {
        for (const float step : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
            if (step > current + 0.001f) return step;
        }
        return 0.0f;
    }

    float SettingsKeys::nextExposure(float current)
    {
        for (const float step : {-2.0f, -1.0f, 0.0f, 1.0f, 2.0f}) {
            if (step > current + 0.001f) return step;
        }
        return -2.0f;
    }

    std::string SettingsKeys::update()
    {
        if (!engine_.settings().developer.enabled) {
            return {}; // the developer tools are off: these are not player controls
        }
        const Lens::Input& input = engine_.input();
        Lens::EngineSettings settings = engine_.settings();
        const Lens::Capabilities& capabilities = engine_.capabilities();

        if (input.wasPressed(Lens::Key::Num3)) {
            settings.graphics.vsync = Lens::nextVsyncMode(capabilities, settings.graphics.vsync);
            const Lens::ApplyResult result = engine_.applySettings(settings);
            return std::format("Vsync: {}{}", vsyncName(engine_.settings().graphics.vsync), adjustedNote(result));
        }
        if (input.wasPressed(Lens::Key::Num4)) {
            if (capabilities.windowModes == 0) {
                return "Window mode: there is no window to change";
            }
            settings.graphics.windowMode = Lens::nextWindowMode(capabilities, settings.graphics.windowMode);
            const Lens::ApplyResult result = engine_.applySettings(settings);
            return std::format("Window mode: {}{}", windowModeName(engine_.settings().graphics.windowMode), adjustedNote(result));
        }
        if (input.wasPressed(Lens::Key::Num5)) {
            settings.graphics.anisotropy = nextCeiling(settings.graphics.anisotropy);
            const Lens::ApplyResult result = engine_.applySettings(settings);
            return std::format("Anisotropy ceiling: {}x{}", engine_.settings().graphics.anisotropy, adjustedNote(result));
        }
        if (input.wasPressed(Lens::Key::Num6)) {
            settings.developer.overlayScale = nextOverlayScale(settings.developer.overlayScale);
            const Lens::ApplyResult result = engine_.applySettings(settings);
            return std::format("Overlay size: {}x{}", engine_.settings().developer.overlayScale, adjustedNote(result));
        }
        if (input.wasPressed(Lens::Key::Num7)) {
            settings.graphics.msaa = Lens::nextMsaaSamples(capabilities, settings.graphics.msaa);
            const Lens::ApplyResult result = engine_.applySettings(settings);
            return std::format("Anti-aliasing: {}", engine_.settings().graphics.msaa == 1 ? std::string("off") : std::format("{}x", engine_.settings().graphics.msaa)) +
                   adjustedNote(result);
        }
        if (input.wasPressed(Lens::Key::Num1)) {
            settings.graphics.shadows = Lens::nextShadowQuality(settings.graphics.shadows);
            const Lens::ApplyResult result = engine_.applySettings(settings);
            return std::format("Shadows: {}{}", shadowQualityName(engine_.settings().graphics.shadows), adjustedNote(result));
        }
        if (input.wasPressed(Lens::Key::Num2)) {
            settings.graphics.hdr = !settings.graphics.hdr;
            engine_.applySettings(settings);
            return std::format("HDR: {}", engine_.settings().graphics.hdr ? "on" : "off");
        }
        if (input.wasPressed(Lens::Key::F6)) {
            settings.graphics.environment = !settings.graphics.environment;
            engine_.applySettings(settings);
            return std::format("Environment (sky lighting and background): {}", engine_.settings().graphics.environment ? "on" : "off");
        }
        if (input.wasPressed(Lens::Key::Num8)) {
            settings.graphics.exposure = nextExposure(settings.graphics.exposure);
            const Lens::ApplyResult result = engine_.applySettings(settings);
            return std::format("Exposure: {:+.0f} stops{}", engine_.settings().graphics.exposure, adjustedNote(result));
        }
        if (input.wasPressed(Lens::Key::Num0)) {
            settings.graphics.toneMapper = Lens::nextToneMapper(settings.graphics.toneMapper);
            const Lens::ApplyResult result = engine_.applySettings(settings);
            return std::format("Tone mapping: {}{}", toneMapperName(engine_.settings().graphics.toneMapper), adjustedNote(result));
        }
        if (input.wasPressed(Lens::Key::Num9)) {
            settings.developer.debugDraw = !settings.developer.debugDraw;
            engine_.applySettings(settings);
            return std::format("Debug shapes: {}", engine_.settings().developer.debugDraw ? "on" : "off");
        }
        if (input.wasPressed(Lens::Key::F4)) {
            settings.graphics.ssao = !settings.graphics.ssao;
            engine_.applySettings(settings);
            return std::format("Ambient occlusion: {}", engine_.settings().graphics.ssao ? "on" : "off");
        }
        if (input.wasPressed(Lens::Key::F2)) {
            settings.graphics.ssgi = !settings.graphics.ssgi;
            engine_.applySettings(settings);
            return std::format("Global illumination: {}", engine_.settings().graphics.ssgi ? "on" : "off");
        }
        if (input.wasPressed(Lens::Key::F8)) {
            settings.graphics.taa = !settings.graphics.taa;
            engine_.applySettings(settings);
            return std::format("Temporal anti-aliasing: {}", engine_.settings().graphics.taa ? "on" : "off");
        }
        if (input.wasPressed(Lens::Key::F10)) {
            settings.graphics.motionBlur = !settings.graphics.motionBlur;
            engine_.applySettings(settings);
            return std::format("Motion blur: {}", engine_.settings().graphics.motionBlur ? "on" : "off");
        }
        if (input.wasPressed(Lens::Key::F11)) {
            settings.graphics.ssr = !settings.graphics.ssr;
            engine_.applySettings(settings);
            return std::format("Reflections: {}", engine_.settings().graphics.ssr ? "on" : "off");
        }
        if (input.wasPressed(Lens::Key::F12)) {
            // The fog is a part of the scene, not a setting: turned off it is kept, so that turning it on again brings back the same fog.
            Lens::Scene& scene = engine_.scene();
            Lens::Fog fog = scene.fog();
            if (fog.density > 0.0f) {
                offFog_ = fog;
                fog.density = 0.0f;
                scene.setFog(fog);
                return "Fog: off";
            }
            scene.setFog(offFog_.density > 0.0f ? offFog_ : World::arenaFog());
            return "Fog: on";
        }
        if (input.wasPressed(Lens::Key::F7)) {
            settings.audio.master = nextVolume(settings.audio.master);
            engine_.applySettings(settings);
            return std::format("Volume: {:.0f}%", engine_.settings().audio.master * 100.0f);
        }
        if (input.wasPressed(Lens::Key::F5)) {
            if (*engine_.settingsFile() == '\0') return "Settings: there is no settings file";
            if (!engine_.saveSettings()) return std::format("Settings not saved: {}", Lens::lastError());
            return std::format("Settings saved to {}", engine_.settingsFile());
        }
        if (input.wasPressed(Lens::Key::F9)) {
            if (*engine_.settingsFile() == '\0') return "Settings: there is no settings file";
            const Lens::ApplyResult result = engine_.loadSettings();
            if (!result.applied) return std::format("Settings not loaded: {}", Lens::lastError());
            return std::format("Settings loaded from {}{}", engine_.settingsFile(), adjustedNote(result));
        }
        return {};
    }

} // Collector

#include "SettingsKeys.hpp"

#include <cstdlib>
#include <filesystem>
#include <format>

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
        if (input.wasPressed(Lens::Key::Num9)) {
            settings.developer.debugDraw = !settings.developer.debugDraw;
            engine_.applySettings(settings);
            return std::format("Debug shapes: {}", engine_.settings().developer.debugDraw ? "on" : "off");
        }
        if (input.wasPressed(Lens::Key::F5)) {
            if (settingsFile_.empty()) return "Settings: there is no settings file";
            if (!Lens::saveSettings(engine_.settings(), settingsFile_.c_str())) return std::format("Settings not saved: {}", Lens::lastError());
            return std::format("Settings saved to {}", settingsFile_);
        }
        if (input.wasPressed(Lens::Key::F9)) {
            if (settingsFile_.empty()) return "Settings: there is no settings file";
            if (!Lens::loadSettings(settingsFile_.c_str(), &settings)) return std::format("Settings not loaded: {}", Lens::lastError());
            const Lens::ApplyResult result = engine_.applySettings(settings);
            return std::format("Settings loaded from {}{}", settingsFile_, adjustedNote(result));
        }
        return {};
    }

    std::string userSettingsFile(const std::string& fileName)
    {
        namespace fs = std::filesystem;
        const auto fromEnvironment = [](const char* name) {
            const char* value = std::getenv(name);
            return value != nullptr ? fs::path(value) : fs::path();
        };

        fs::path folder;
#if defined(_WIN32)
        folder = fromEnvironment("APPDATA") / "Lens";
#elif defined(__APPLE__)
        folder = fromEnvironment("HOME") / "Library" / "Application Support" / "Lens";
#else
        const fs::path config = fromEnvironment("XDG_CONFIG_HOME");
        folder = !config.empty() ? config / "lens" : fromEnvironment("HOME") / ".config" / "lens";
#endif
        std::error_code error;
        fs::create_directories(folder, error); // if this fails, saving reports it; loading just finds no file
        return (folder / fileName).string();
    }

} // Collector

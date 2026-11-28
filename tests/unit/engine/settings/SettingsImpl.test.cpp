// Tests of SettingsImpl: limiting, reading and writing the engine's settings.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <string>
#include <lens/Api.hpp>
#include "util/diagnostics/Errors.hpp"
#include "engine/input/ActionsImpl.hpp"
#include "engine/settings/SettingsImpl.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    Capabilities windowCapabilities()
    {
        Capabilities capabilities;
        capabilities.vsyncModes = 0b110; // On and LowLatency, but no way to turn vsync off
        capabilities.windowModes = 0b111;
        capabilities.maxAnisotropy = 8.0f;
        return capabilities;
    }

    std::filesystem::path settingsPath(const std::string& name)
    {
        return std::filesystem::temp_directory_path() / name;
    }

} // namespace

TEST_CASE("settings that fit the machine are left alone")
{
    EngineSettings wanted;
    wanted.graphics.anisotropy = 8.0f; // the machine's limit
    bool adjusted = true;
    const EngineSettings result = clampSettings(wanted, windowCapabilities(), &adjusted);
    CHECK_FALSE(adjusted);
    CHECK(result.graphics.vsync == VsyncMode::On);
    CHECK(result.graphics.anisotropy == doctest::Approx(8.0f));
}

TEST_CASE("the default anisotropy is limited to what the GPU can do")
{
    bool adjusted = false;
    const EngineSettings result = clampSettings(EngineSettings{}, windowCapabilities(), &adjusted); // asks for 16, the machine has 8
    CHECK(adjusted);
    CHECK(result.graphics.anisotropy == doctest::Approx(8.0f));
}

TEST_CASE("settings are limited to what the machine supports")
{
    EngineSettings wanted;
    wanted.graphics.vsync = VsyncMode::Off;               // not offered
    wanted.graphics.windowSize = {10, 100000};            // too small, too large
    wanted.graphics.anisotropy = 100.0f;                  // above the GPU's limit
    Capabilities capabilities = windowCapabilities();
    capabilities.windowModes = 0b001;                     // only windowed
    wanted.graphics.windowMode = WindowMode::Fullscreen;  // not offered

    bool adjusted = false;
    const EngineSettings result = clampSettings(wanted, capabilities, &adjusted);
    CHECK(adjusted);
    CHECK(result.graphics.vsync == VsyncMode::On);
    CHECK(result.graphics.windowMode == WindowMode::Windowed);
    CHECK(result.graphics.windowSize.width == minimumWindowSide);
    CHECK(result.graphics.windowSize.height == maximumWindowSide);
    CHECK(result.graphics.anisotropy == doctest::Approx(8.0f));
}

TEST_CASE("fullscreen becomes borderless where it is not offered, and windowed where nothing is")
{
    Capabilities noFullscreen = windowCapabilities();
    noFullscreen.windowModes = 0b011; // windowed and borderless: like macOS
    EngineSettings wanted;
    wanted.graphics.windowMode = WindowMode::Fullscreen;

    bool adjusted = false;
    EngineSettings result = clampSettings(wanted, noFullscreen, &adjusted);
    CHECK(adjusted);
    CHECK(result.graphics.windowMode == WindowMode::Borderless);   // the closest thing: the whole screen

    Capabilities noWindow = windowCapabilities();
    noWindow.windowModes = 0;                                       // no window at all
    CHECK(clampSettings(wanted, noWindow, nullptr).graphics.windowMode == WindowMode::Windowed);

    wanted.graphics.windowMode = WindowMode::Borderless;
    noFullscreen.windowModes = 0b001;                               // only windowed
    CHECK(clampSettings(wanted, noFullscreen, nullptr).graphics.windowMode == WindowMode::Windowed);
}

TEST_CASE("the overlay scale is limited and survives a file")
{
    EngineSettings wanted;
    wanted.performance.threads = -4;
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).performance.threads == 0); // automatic
    wanted.performance.threads = 1000;
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).performance.threads == maximumThreads);
    wanted.performance.threads = 8;
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).performance.threads == 8);
    wanted.performance.threads = 0;
    wanted.developer.overlayPageKey = static_cast<Key>(1000);
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).developer.overlayPageKey == Key::Count);
    wanted.developer.overlayPageKey = Key::F4;
    wanted.developer.historyFrames = 5;
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).developer.historyFrames == minimumHistoryFrames);
    wanted.developer.historyFrames = 1000000;
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).developer.historyFrames == maximumHistoryFrames);
    wanted.developer.historyFrames = 600;
    wanted.developer.hitchMs = -3.0f;
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).developer.hitchMs == 0.0f);
    wanted.developer.hitchMs = std::nanf("");
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).developer.hitchMs == 0.0f);
    wanted.developer.hitchMs = 1.0e9f;
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).developer.hitchMs == doctest::Approx(maximumHitchMs));
    wanted.developer.hitchMs = 0.0f;
    wanted.developer.overlayScale = 100.0f;
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).developer.overlayScale == doctest::Approx(maximumOverlayScale));
    wanted.developer.overlayScale = 0.0f;
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).developer.overlayScale == doctest::Approx(minimumOverlayScale));
    wanted.developer.overlayScale = std::nanf("");
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).developer.overlayScale == doctest::Approx(1.0f));
    wanted.developer.overlayScale = 1.5f;
    bool adjusted = true;
    CHECK(clampSettings(wanted, windowCapabilities(), &adjusted).developer.overlayScale == doctest::Approx(1.5f));
    CHECK(adjusted); // only because the default anisotropy of 16 is above this machine's 8

    const auto path = settingsPath("lens_settings_overlayscale.json");
    saveSettingsFile(path, wanted);
    EngineSettings loaded;
    loadSettingsFile(path, loaded);
    std::filesystem::remove(path);
    CHECK(loaded.developer.overlayScale == doctest::Approx(1.5f));
}

TEST_CASE("nonsense anisotropy becomes off")
{
    EngineSettings wanted;
    wanted.graphics.anisotropy = std::nanf("");
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).graphics.anisotropy == doctest::Approx(1.0f));
    wanted.graphics.anisotropy = -3.0f;
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).graphics.anisotropy == doctest::Approx(1.0f));
}

TEST_CASE("nextVsyncMode cycles through the supported modes")
{
    Capabilities capabilities;
    capabilities.vsyncModes = 0b111; // all three
    CHECK(nextVsyncMode(capabilities, VsyncMode::Off) == VsyncMode::On);
    CHECK(nextVsyncMode(capabilities, VsyncMode::On) == VsyncMode::LowLatency);
    CHECK(nextVsyncMode(capabilities, VsyncMode::LowLatency) == VsyncMode::Off);

    capabilities.vsyncModes = 0b011; // Off and On only (macOS offers no mailbox mode)
    CHECK(nextVsyncMode(capabilities, VsyncMode::On) == VsyncMode::Off); // LowLatency is skipped
    CHECK(nextVsyncMode(capabilities, VsyncMode::Off) == VsyncMode::On);

    capabilities.vsyncModes = 0b010; // only On
    CHECK(nextVsyncMode(capabilities, VsyncMode::On) == VsyncMode::On);
}

TEST_CASE("settings survive a trip through a file")
{
    EngineSettings original;
    original.graphics.vsync = VsyncMode::LowLatency;
    original.graphics.windowMode = WindowMode::Borderless;
    original.graphics.windowSize = {1920, 1080};
    original.graphics.anisotropy = 4.0f;
    original.developer.collectStats = false;
    original.developer.enabled = true;
    original.developer.overlay = false;
    original.developer.overlayKey = Key::F9;
    original.developer.frameRateInTitle = true;
    original.graphics.exposure = -1.5f;
    original.graphics.toneMapper = ToneMapper::Neutral;
    original.graphics.hdr = false;
    original.graphics.shadows = ShadowQuality::High;
    original.graphics.environment = false;

    const auto path = settingsPath("lens_settings_roundtrip.json");
    saveSettingsFile(path, original);
    EngineSettings loaded;
    loadSettingsFile(path, loaded);
    std::filesystem::remove(path);

    CHECK(loaded.graphics.vsync == VsyncMode::LowLatency);
    CHECK(loaded.graphics.windowMode == WindowMode::Borderless);
    CHECK(loaded.graphics.windowSize == SizeI{1920, 1080});
    CHECK(loaded.graphics.anisotropy == doctest::Approx(4.0f));
    CHECK_FALSE(loaded.developer.collectStats);
    CHECK(loaded.developer.enabled);
    CHECK_FALSE(loaded.developer.overlay);
    CHECK(loaded.developer.overlayKey == Key::F9);
    CHECK(loaded.developer.frameRateInTitle);
    CHECK(loaded.graphics.exposure == doctest::Approx(-1.5f));
    CHECK(loaded.graphics.toneMapper == ToneMapper::Neutral);
    CHECK_FALSE(loaded.graphics.hdr);
    CHECK(loaded.graphics.shadows == ShadowQuality::High);
    CHECK_FALSE(loaded.graphics.environment);
}

TEST_CASE("every setting is written to the file and read back from it, none is left out of either")
{
    // Every value differs from its default, so a setting that is only read, or only written, or in neither, shows as a value that did not come back.
    EngineSettings original;
    original.graphics.vsync = VsyncMode::Off;
    original.graphics.windowMode = WindowMode::Fullscreen;
    original.graphics.windowSize = {800, 600};
    original.graphics.anisotropy = 2.0f;
    original.graphics.msaa = 4;
    original.graphics.exposure = 2.5f;
    original.graphics.toneMapper = ToneMapper::Reinhard;
    original.graphics.hdr = false;
    original.graphics.shadows = ShadowQuality::Low;
    original.graphics.environment = false;
    original.graphics.culling = false;
    original.graphics.instancing = false;
    original.graphics.lightCulling = false;
    original.physics.stepsPerSecond = 120;
    original.physics.timeScale = 0.5f;
    original.physics.maxBodies = 9000;
    original.performance.threads = 6;
    original.input.mouseSensitivity = 2.5f;
    original.input.invertY = true;
    original.input.gamepadDeadZone = 0.4f;
    original.developer.enabled = true;
    original.developer.collectStats = false;
    original.developer.profiler = true;
    original.developer.historyFrames = 1200;
    original.developer.hitchMs = 33.5f;
    original.developer.overlay = false;
    original.developer.debugDraw = false;
    original.developer.frameRateInTitle = true;
    original.developer.overlayKey = Key::Count; // "none" is an answer too
    original.developer.overlayPageKey = Key::F8;
    original.developer.overlayScale = 1.5f;

    const auto path = settingsPath("lens_settings_every_field.json");
    saveSettingsFile(path, original);
    EngineSettings loaded;
    loadSettingsFile(path, loaded);
    std::filesystem::remove(path);

    CHECK(loaded.graphics.vsync == original.graphics.vsync);
    CHECK(loaded.graphics.windowMode == original.graphics.windowMode);
    CHECK(loaded.graphics.windowSize == original.graphics.windowSize);
    CHECK(loaded.graphics.anisotropy == doctest::Approx(original.graphics.anisotropy));
    CHECK(loaded.graphics.msaa == original.graphics.msaa);
    CHECK(loaded.graphics.exposure == doctest::Approx(original.graphics.exposure));
    CHECK(loaded.graphics.toneMapper == original.graphics.toneMapper);
    CHECK(loaded.graphics.hdr == original.graphics.hdr);
    CHECK(loaded.graphics.shadows == original.graphics.shadows);
    CHECK(loaded.graphics.environment == original.graphics.environment);
    CHECK(loaded.graphics.culling == original.graphics.culling);
    CHECK(loaded.graphics.instancing == original.graphics.instancing);
    CHECK(loaded.graphics.lightCulling == original.graphics.lightCulling);
    CHECK(loaded.physics.stepsPerSecond == 120);
    CHECK(loaded.physics.timeScale == doctest::Approx(0.5f));
    CHECK(loaded.physics.maxBodies == 9000);
    CHECK(loaded.performance.threads == 6);
    CHECK(loaded.input.mouseSensitivity == doctest::Approx(original.input.mouseSensitivity));
    CHECK(loaded.input.invertY == original.input.invertY);
    CHECK(loaded.input.gamepadDeadZone == doctest::Approx(original.input.gamepadDeadZone));
    CHECK(loaded.developer.enabled == original.developer.enabled);
    CHECK(loaded.developer.collectStats == original.developer.collectStats);
    CHECK(loaded.developer.profiler == original.developer.profiler);
    CHECK(loaded.developer.historyFrames == original.developer.historyFrames);
    CHECK(loaded.developer.hitchMs == doctest::Approx(original.developer.hitchMs));
    CHECK(loaded.developer.overlay == original.developer.overlay);
    CHECK(loaded.developer.debugDraw == original.developer.debugDraw);
    CHECK(loaded.developer.frameRateInTitle == original.developer.frameRateInTitle);
    CHECK(loaded.developer.overlayKey == original.developer.overlayKey);
    CHECK(loaded.developer.overlayPageKey == original.developer.overlayPageKey);
    CHECK(loaded.developer.overlayScale == doctest::Approx(original.developer.overlayScale));
}

TEST_CASE("a value of the wrong kind, or a key that is not a key, keeps the setting as it was")
{
    EngineSettings settings;
    settings.developer.overlayKey = Key::F9;
    settings.graphics.msaa = 4;
    const auto path = settingsPath("lens_settings_wrong_kinds.json");
    {
        std::ofstream file(path);
        file << R"({ "graphics": { "msaa": "four", "windowSize": [1, "x"], "hdr": 1, "exposure": "bright", "vsync": 2 },
                     "developer": { "overlayKey": "NotAKey", "overlayScale": true } })";
    }
    loadSettingsFile(path, settings);
    std::filesystem::remove(path);

    CHECK(settings.graphics.msaa == 4);
    CHECK(settings.graphics.windowSize == SizeI{1280, 720});
    CHECK(settings.graphics.hdr);
    CHECK(settings.graphics.exposure == doctest::Approx(0.0f));
    CHECK(settings.graphics.vsync == VsyncMode::On);
    CHECK(settings.developer.overlayKey == Key::F9);
    CHECK(settings.developer.overlayScale == doctest::Approx(1.0f));
}

TEST_CASE("every shadow quality has a name in the file and is read back, an unknown name is ignored, and a quality that does not exist becomes Medium")
{
    for (const ShadowQuality quality : {ShadowQuality::Off, ShadowQuality::Low, ShadowQuality::Medium, ShadowQuality::High}) {
        EngineSettings original;
        original.graphics.shadows = quality;
        const auto path = settingsPath("lens_settings_shadows.json");
        saveSettingsFile(path, original);
        EngineSettings loaded;
        loaded.graphics.shadows = quality == ShadowQuality::Off ? ShadowQuality::High : ShadowQuality::Off; // something else, so a read must change it
        loadSettingsFile(path, loaded);
        std::filesystem::remove(path);
        CHECK(loaded.graphics.shadows == quality);
    }
    const auto path = settingsPath("lens_settings_shadows_unknown.json");
    {
        std::ofstream file(path);
        file << R"({ "graphics": { "shadows": "ultra" } })";
    }
    EngineSettings loaded;
    loaded.graphics.shadows = ShadowQuality::Low;
    loadSettingsFile(path, loaded);
    std::filesystem::remove(path);
    CHECK(loaded.graphics.shadows == ShadowQuality::Low);

    EngineSettings wanted;
    wanted.graphics.anisotropy = 8.0f;
    wanted.graphics.shadows = static_cast<ShadowQuality>(42);
    bool adjusted = false;
    CHECK(clampSettings(wanted, windowCapabilities(), &adjusted).graphics.shadows == ShadowQuality::Medium);
    CHECK(adjusted);
}

TEST_CASE("every tone mapper has a name in the file and is read back from it, and an unknown name is ignored")
{
    for (const ToneMapper mapper : {ToneMapper::Aces, ToneMapper::Reinhard, ToneMapper::Neutral, ToneMapper::Linear}) {
        EngineSettings original;
        original.graphics.toneMapper = mapper;
        const auto path = settingsPath("lens_settings_tone.json");
        saveSettingsFile(path, original);
        EngineSettings loaded;
        loaded.graphics.toneMapper = ToneMapper::Aces == mapper ? ToneMapper::Linear : ToneMapper::Aces; // something else, so a read must change it
        loadSettingsFile(path, loaded);
        std::filesystem::remove(path);
        CHECK(loaded.graphics.toneMapper == mapper);
    }
    const auto path = settingsPath("lens_settings_tone_unknown.json");
    {
        std::ofstream file(path);
        file << R"({ "graphics": { "toneMapper": "filmic-9000", "exposure": "bright" } })";
    }
    EngineSettings loaded;
    loaded.graphics.toneMapper = ToneMapper::Reinhard;
    loaded.graphics.exposure = 1.0f;
    loadSettingsFile(path, loaded);
    std::filesystem::remove(path);
    CHECK(loaded.graphics.toneMapper == ToneMapper::Reinhard); // what the file cannot say keeps its value
    CHECK(loaded.graphics.exposure == 1.0f);
}

TEST_CASE("the exposure is limited to its range and a number that is not one means none, and a tone mapper that does not exist becomes ACES")
{
    EngineSettings wanted;
    wanted.graphics.anisotropy = 8.0f; // what the machine of these tests can do, so nothing else is adjusted
    bool adjusted = false;
    wanted.graphics.exposure = 50.0f;
    CHECK(clampSettings(wanted, windowCapabilities(), &adjusted).graphics.exposure == maximumExposure);
    CHECK(adjusted);
    wanted.graphics.exposure = -50.0f;
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).graphics.exposure == minimumExposure);
    wanted.graphics.exposure = std::nanf("");
    CHECK(clampSettings(wanted, windowCapabilities(), &adjusted).graphics.exposure == 0.0f);
    CHECK(adjusted);
    wanted.graphics.exposure = 2.0f;
    CHECK(clampSettings(wanted, windowCapabilities(), &adjusted).graphics.exposure == 2.0f);
    CHECK_FALSE(adjusted);

    wanted.graphics.toneMapper = static_cast<ToneMapper>(77);
    CHECK(clampSettings(wanted, windowCapabilities(), &adjusted).graphics.toneMapper == ToneMapper::Aces);
    CHECK(adjusted);
}

TEST_CASE("a settings file may hold only some of the settings, and unknown things are ignored")
{
    const auto path = settingsPath("lens_settings_partial.json");
    std::ofstream(path) << R"({
        // comments are allowed
        "version": 99,
        "somethingNew": [1, 2, 3],
        "graphics": { "vsync": "off", "futureOption": true, "anisotropy": "lots", "windowMode": "sideways" },
        "developer": { "overlayKey": "none" }
    })";

    EngineSettings settings;
    settings.graphics.anisotropy = 4.0f;
    settings.graphics.windowMode = WindowMode::Fullscreen;
    loadSettingsFile(path, settings);
    std::filesystem::remove(path);

    CHECK(settings.graphics.vsync == VsyncMode::Off);                   // read
    CHECK(settings.graphics.anisotropy == doctest::Approx(4.0f));        // "lots" is not a number: kept
    CHECK(settings.graphics.windowMode == WindowMode::Fullscreen);       // "sideways" is not a mode: kept
    CHECK(settings.graphics.windowSize == SizeI{1280, 720});             // not in the file: kept
    CHECK(settings.developer.overlayKey == Key::Count);                  // "none" means no key
}

TEST_CASE("settings file errors name the file")
{
    EngineSettings settings;
    CHECK_THROWS_WITH_AS(loadSettingsFile("/no/such/settings.json", settings), doctest::Contains("settings.json"), std::runtime_error);

    const auto broken = settingsPath("lens_settings_broken.json");
    std::ofstream(broken) << "{ \"graphics\": ";
    CHECK_THROWS_WITH_AS(loadSettingsFile(broken, settings), doctest::Contains("lens_settings_broken.json"), std::runtime_error);
    std::filesystem::remove(broken);

    const auto array = settingsPath("lens_settings_array.json");
    std::ofstream(array) << "[1, 2]";
    CHECK_THROWS_WITH_AS(loadSettingsFile(array, settings), doctest::Contains("JSON object"), std::runtime_error);
    std::filesystem::remove(array);

    CHECK_THROWS_WITH_AS(saveSettingsFile("/no/such/folder/settings.json", settings), doctest::Contains("cannot be written"), std::runtime_error);
}

TEST_CASE("anti-aliasing is limited to a count the machine supports")
{
    Capabilities capabilities = windowCapabilities();
    capabilities.msaaSamples = 1 | 2 | 4;           // no 8

    EngineSettings wanted;
    wanted.graphics.anisotropy = 8.0f;              // keep the other limits out of this test
    const auto clamped = [&](int msaa, bool* adjusted) {
        wanted.graphics.msaa = msaa;
        return clampSettings(wanted, capabilities, adjusted).graphics.msaa;
    };
    bool adjusted = true;
    CHECK(clamped(4, &adjusted) == 4);
    CHECK_FALSE(adjusted);
    CHECK(clamped(8, &adjusted) == 4);              // the highest there is
    CHECK(adjusted);
    CHECK(clamped(3, &adjusted) == 2);              // not a power of two: the count below
    CHECK(clamped(100, &adjusted) == 4);
    CHECK(clamped(0, &adjusted) == 1);
    CHECK(clamped(-5, &adjusted) == 1);
    capabilities.msaaSamples = 1;                   // a machine that cannot anti-alias
    CHECK(clamped(4, &adjusted) == 1);
}

TEST_CASE("nextMsaaSamples cycles through the supported counts")
{
    Capabilities capabilities;
    capabilities.msaaSamples = 1 | 2 | 4 | 8;
    CHECK(nextMsaaSamples(capabilities, 1) == 2);
    CHECK(nextMsaaSamples(capabilities, 2) == 4);
    CHECK(nextMsaaSamples(capabilities, 4) == 8);
    CHECK(nextMsaaSamples(capabilities, 8) == 1);

    capabilities.msaaSamples = 1 | 4;               // 2 and 8 are not offered
    CHECK(nextMsaaSamples(capabilities, 1) == 4);
    CHECK(nextMsaaSamples(capabilities, 4) == 1);

    capabilities.msaaSamples = 1;
    CHECK(nextMsaaSamples(capabilities, 1) == 1);

    CHECK(capabilities.supportsMsaa(1));
    CHECK_FALSE(capabilities.supportsMsaa(4));
    CHECK_FALSE(capabilities.supportsMsaa(3));      // not a count at all
    CHECK_FALSE(capabilities.supportsMsaa(0));
}

TEST_CASE("the anti-aliasing setting survives a file, and a wrong type keeps the old value")
{
    EngineSettings original;
    original.graphics.msaa = 4;
    const auto path = settingsPath("lens_settings_msaa.json");
    saveSettingsFile(path, original);
    EngineSettings loaded;
    loadSettingsFile(path, loaded);
    CHECK(loaded.graphics.msaa == 4);

    std::ofstream(path) << R"({ "graphics": { "msaa": "lots" } })";
    EngineSettings keeps;
    keeps.graphics.msaa = 2;
    loadSettingsFile(path, keeps);
    std::filesystem::remove(path);
    CHECK(keeps.graphics.msaa == 2);
}

TEST_CASE("the public settings functions load and save a file, and report what is wrong")
{
    const auto path = std::filesystem::temp_directory_path() / "lens_settings_public.json";
    EngineSettings written;
    written.graphics.vsync = VsyncMode::Off;
    written.graphics.windowMode = WindowMode::Fullscreen;
    written.graphics.msaa = 4;
    CHECK(saveSettings(written, path.string().c_str()));

    EngineSettings read;
    CHECK(loadSettings(path.string().c_str(), &read));
    CHECK(read.graphics.vsync == VsyncMode::Off);
    CHECK(read.graphics.windowMode == WindowMode::Fullscreen);
    CHECK(read.graphics.msaa == 4);
    std::filesystem::remove(path);

    setLastError("");
    CHECK_FALSE(loadSettings(nullptr, &read));
    CHECK_FALSE(loadSettings(path.string().c_str(), nullptr));
    CHECK_FALSE(loadSettings("/definitely/not/here.json", &read));
    CHECK(std::string(lastError()).find("here.json") != std::string::npos);
    CHECK_FALSE(saveSettings(written, nullptr));
    setLastError("");
    CHECK_FALSE(saveSettings(written, "/definitely/not/here/settings.json"));
    CHECK(std::string(lastError()).find("cannot be written") != std::string::npos);
}

TEST_CASE("every vsync and window mode is written under its own name")
{
    const auto path = std::filesystem::temp_directory_path() / "lens_settings_names.json";
    for (const VsyncMode vsync : {VsyncMode::Off, VsyncMode::On, VsyncMode::LowLatency}) {
        for (const WindowMode mode : {WindowMode::Windowed, WindowMode::Borderless, WindowMode::Fullscreen}) {
            EngineSettings settings;
            settings.graphics.vsync = vsync;
            settings.graphics.windowMode = mode;
            REQUIRE(saveSettings(settings, path.string().c_str()));
            EngineSettings back;
            REQUIRE(loadSettings(path.string().c_str(), &back));
            CHECK(back.graphics.vsync == vsync);
            CHECK(back.graphics.windowMode == mode);
        }
    }
    std::filesystem::remove(path);
}

TEST_CASE("the mouse and gamepad settings are brought into their ranges, and a number that is not a number becomes the default")
{
    EngineSettings wanted;
    wanted.input.mouseSensitivity = 1000.0f;
    wanted.input.gamepadDeadZone = 5.0f;
    bool adjusted = false;
    EngineSettings limited = clampSettings(wanted, windowCapabilities(), &adjusted);
    CHECK(adjusted);
    CHECK(limited.input.mouseSensitivity == maximumMouseSensitivity);
    CHECK(limited.input.gamepadDeadZone == maximumGamepadDeadZone);

    wanted.input.mouseSensitivity = -4.0f;
    wanted.input.gamepadDeadZone = -0.5f;
    limited = clampSettings(wanted, windowCapabilities(), &adjusted);
    CHECK(limited.input.mouseSensitivity == minimumMouseSensitivity);
    CHECK(limited.input.gamepadDeadZone == 0.0f);

    wanted.input.mouseSensitivity = std::numeric_limits<float>::quiet_NaN();
    wanted.input.gamepadDeadZone = std::numeric_limits<float>::quiet_NaN();
    limited = clampSettings(wanted, windowCapabilities(), &adjusted);
    CHECK(limited.input.mouseSensitivity == 1.0f);
    CHECK(limited.input.gamepadDeadZone == doctest::Approx(0.15f));

    const EngineSettings defaults = clampSettings({}, windowCapabilities(), nullptr); // the defaults are within the ranges
    CHECK(defaults.input.mouseSensitivity == EngineSettings{}.input.mouseSensitivity);
    CHECK(defaults.input.gamepadDeadZone == EngineSettings{}.input.gamepadDeadZone);
}

TEST_CASE("the player's bindings are written in the input section with the settings, and read back into actions")
{
    InputImpl input;
    ActionsImpl actions(input);
    const ActionHandle jump = actions.define("jump", ActionKind::Button, "Jump", {Key::Space});
    actions.define("move_x", ActionKind::Axis, "Move", {{Key::D, +1.0f}, {Key::A, -1.0f}});
    const InputSource mine[] = {InputSource(Key::J), InputSource(GamepadButton::B)};
    actions.setBindings(jump, mine, 2);

    EngineSettings settings;
    settings.input.mouseSensitivity = 3.0f;
    const auto path = settingsPath("lens_settings_bindings.json");
    saveSettingsFile(path, settings, &actions);

    // The file has the settings and the one binding that differs, and not the one that does not.
    std::ifstream file(path);
    const nlohmann::json root = nlohmann::json::parse(file);
    REQUIRE(root["input"].contains("bindings"));
    CHECK(root["input"]["bindings"].size() == 1);
    CHECK(root["input"]["bindings"]["jump"] == nlohmann::json::array({"key:J", "pad:B"}));
    CHECK(root["input"]["mouseSensitivity"] == 3.0);

    // A game that starts later reads the file first, and defines its actions after: the player's choice wins over the defaults.
    InputImpl otherInput;
    ActionsImpl other(otherInput);
    EngineSettings loaded;
    loadSettingsFile(path, loaded, &other);
    std::filesystem::remove(path);
    CHECK(loaded.input.mouseSensitivity == doctest::Approx(3.0f));
    const ActionHandle again = other.define("jump", ActionKind::Button, "Jump", {Key::Space});
    CHECK(other.binding(again, 0) == InputSource(Key::J));
    CHECK(other.binding(again, 1) == InputSource(GamepadButton::B));
    const ActionHandle untouched = other.define("move_x", ActionKind::Axis, "Move", {{Key::D, +1.0f}, {Key::A, -1.0f}});
    CHECK(other.binding(untouched, 0) == InputSource(Key::D, +1.0f)); // not in the file: the game's default
}

TEST_CASE("a settings file without actions given to it ignores the bindings, and one without bindings changes none")
{
    InputImpl input;
    ActionsImpl actions(input);
    const ActionHandle jump = actions.define("jump", ActionKind::Button, "Jump", {Key::Space});
    const auto path = settingsPath("lens_settings_nobindings.json");
    {
        std::ofstream file(path);
        file << R"({ "input": { "mouseSensitivity": 2, "bindings": { "jump": ["key:J"] } } })";
    }
    EngineSettings loaded;
    loadSettingsFile(path, loaded); // no actions: the bindings are not read
    CHECK(loaded.input.mouseSensitivity == doctest::Approx(2.0f));
    CHECK(actions.binding(jump, 0) == InputSource(Key::Space));

    {
        std::ofstream file(path);
        file << R"({ "input": { "mouseSensitivity": 2 } })";
    }
    loadSettingsFile(path, loaded, &actions); // the file says nothing about bindings: they stay
    CHECK(actions.binding(jump, 0) == InputSource(Key::Space));

    {
        std::ofstream file(path);
        file << R"({ "input": { "bindings": 5 } })";
    }
    CHECK_NOTHROW(loadSettingsFile(path, loaded, &actions)); // bindings that are not an object: ignored
    std::filesystem::remove(path);
}

TEST_CASE("the physics rate and time scale are brought into their ranges, and a time scale that is not a number becomes 1")
{
    EngineSettings wanted;
    wanted.physics.stepsPerSecond = 5000;
    wanted.physics.timeScale = 100.0f;
    EngineSettings limited = clampSettings(wanted, windowCapabilities(), nullptr);
    CHECK(limited.physics.stepsPerSecond == maximumStepsPerSecond);
    CHECK(limited.physics.timeScale == maximumTimeScale);

    wanted.physics.stepsPerSecond = 0;
    wanted.physics.timeScale = -1.0f;
    limited = clampSettings(wanted, windowCapabilities(), nullptr);
    CHECK(limited.physics.stepsPerSecond == minimumStepsPerSecond);
    CHECK(limited.physics.timeScale == 0.0f);

    wanted.physics.timeScale = std::numeric_limits<float>::quiet_NaN();
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).physics.timeScale == 1.0f);
    CHECK(clampSettings({}, windowCapabilities(), nullptr).physics.stepsPerSecond == 60);
}

TEST_CASE("the number of rigid bodies is 4096 by default and brought into its range")
{
    CHECK(clampSettings({}, windowCapabilities(), nullptr).physics.maxBodies == 4096);
    EngineSettings wanted;
    wanted.physics.maxBodies = 10'000'000;
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).physics.maxBodies == maximumBodyLimit);
    wanted.physics.maxBodies = 0;
    CHECK(clampSettings(wanted, windowCapabilities(), nullptr).physics.maxBodies == minimumBodyLimit);
}

TEST_CASE("the audio settings are limited to 0 to 1 and survive a file")
{
    EngineSettings wanted;
    wanted.audio.master = 3.0f;
    wanted.audio.music = -1.0f;
    wanted.audio.effects = std::nanf("");
    const EngineSettings clamped = clampSettings(wanted, windowCapabilities(), nullptr);
    CHECK(clamped.audio.master == doctest::Approx(1.0f));
    CHECK(clamped.audio.music == doctest::Approx(0.0f));
    CHECK(clamped.audio.effects == doctest::Approx(1.0f));

    wanted.audio = {0.8f, 0.4f, 0.6f, true};
    const auto path = settingsPath("lens_settings_audio.json");
    saveSettingsFile(path, wanted);
    EngineSettings loaded;
    loadSettingsFile(path, loaded);
    std::filesystem::remove(path);
    CHECK(loaded.audio.master == doctest::Approx(0.8f));
    CHECK(loaded.audio.music == doctest::Approx(0.4f));
    CHECK(loaded.audio.effects == doctest::Approx(0.6f));
    CHECK(loaded.audio.muted);
}

TEST_CASE("an old settings file without audio keeps the audio defaults, and a damaged audio section is ignored")
{
    const auto path = settingsPath("lens_settings_noaudio.json");
    std::ofstream(path) << R"({ "version": 1, "graphics": { "msaa": 1 }, "audio": { "master": "loud", "muted": 3, "music": 0.25 } })";
    EngineSettings loaded;
    loadSettingsFile(path, loaded);
    std::filesystem::remove(path);
    CHECK(loaded.audio.master == doctest::Approx(1.0f)); // not a number: left as it was
    CHECK_FALSE(loaded.audio.muted);
    CHECK(loaded.audio.music == doctest::Approx(0.25f));
}

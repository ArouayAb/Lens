// Tests of SettingsImpl: limiting, reading and writing the engine's settings.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <lens/Api.hpp>
#include "util/Errors.hpp"
#include "engine/SettingsImpl.hpp"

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
    original.developer.enabled = true;
    original.developer.collectStats = false;
    original.developer.overlay = false;
    original.developer.debugDraw = false;
    original.developer.frameRateInTitle = true;
    original.developer.overlayKey = Key::Count; // "none" is an answer too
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
    CHECK(loaded.developer.enabled == original.developer.enabled);
    CHECK(loaded.developer.collectStats == original.developer.collectStats);
    CHECK(loaded.developer.overlay == original.developer.overlay);
    CHECK(loaded.developer.debugDraw == original.developer.debugDraw);
    CHECK(loaded.developer.frameRateInTitle == original.developer.frameRateInTitle);
    CHECK(loaded.developer.overlayKey == original.developer.overlayKey);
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

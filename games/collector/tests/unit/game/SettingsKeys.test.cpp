// Tests of Collector's SettingsKeys.
#include <doctest/doctest.h>

#include "game/SettingsKeys.hpp"
#include "game/World.hpp"

#include <filesystem>
#include "CollectorSupport.hpp"

using namespace Collector;
using namespace CollectorTest;

TEST_CASE("the anisotropy ceiling cycles 1, 4, 16")
{
    CHECK(SettingsKeys::nextCeiling(1.0f) == 4.0f);
    CHECK(SettingsKeys::nextCeiling(4.0f) == 16.0f);
    CHECK(SettingsKeys::nextCeiling(16.0f) == 1.0f);
    CHECK(SettingsKeys::nextCeiling(8.0f) == 16.0f); // anything in between goes to the next step
}

TEST_CASE("the settings keys are developer shortcuts: they do nothing while the developer tools are off")
{
    auto engine = makeEngine(false);
    SettingsKeys keys(*engine);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num5).empty());
    CHECK(engine->settings().graphics.anisotropy == doctest::Approx(16.0f)); // unchanged
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num6).empty());
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F5).empty());

    // Turning the developer tools on (the game or the player's settings file does that) brings them back.
    Lens::EngineSettings settings = engine->settings();
    settings.developer.enabled = true;
    engine->applySettings(settings);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num5) == "Anisotropy ceiling: 1x");
}

TEST_CASE("key 6 changes the size of the overlay text")
{
    CHECK(SettingsKeys::nextOverlayScale(0.75f) == 1.0f);
    CHECK(SettingsKeys::nextOverlayScale(1.0f) == 1.5f);
    CHECK(SettingsKeys::nextOverlayScale(1.5f) == 2.0f);
    CHECK(SettingsKeys::nextOverlayScale(2.0f) == 0.75f);

    auto engine = makeEngine();
    SettingsKeys keys(*engine);
    CHECK(engine->settings().developer.overlayScale == doctest::Approx(1.0f));
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num6) == "Overlay size: 1.5x");
    CHECK(engine->settings().developer.overlayScale == doctest::Approx(1.5f));
}

TEST_CASE("key 8 steps through the exposure, and key 0 through the tone mappers")
{
    CHECK(SettingsKeys::nextExposure(-2.0f) == -1.0f);
    CHECK(SettingsKeys::nextExposure(0.0f) == 1.0f);
    CHECK(SettingsKeys::nextExposure(2.0f) == -2.0f);
    CHECK(SettingsKeys::nextExposure(0.5f) == 1.0f); // anything in between goes to the next step

    auto engine = makeEngine();
    SettingsKeys keys(*engine);
    REQUIRE(engine->settings().graphics.exposure == 0.0f);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num8) == "Exposure: +1 stops");
    CHECK(engine->settings().graphics.exposure == 1.0f);

    REQUIRE(engine->settings().graphics.toneMapper == Lens::ToneMapper::Aces);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num0) == "Tone mapping: Reinhard");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num0) == "Tone mapping: Neutral");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num0) == "Tone mapping: linear (cut at 1)");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num0) == "Tone mapping: ACES"); // and around
}

TEST_CASE("key 1 steps through the shadow qualities and around")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine);
    REQUIRE(engine->settings().graphics.shadows == Lens::ShadowQuality::Medium);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num1) == "Shadows: high");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num1) == "Shadows: off");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num1) == "Shadows: low");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num1) == "Shadows: medium");
}

TEST_CASE("key 2 turns HDR off and on")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine);
    REQUIRE(engine->settings().graphics.hdr);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num2) == "HDR: off");
    CHECK_FALSE(engine->settings().graphics.hdr);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num2) == "HDR: on");
    CHECK(engine->settings().graphics.hdr);
}

TEST_CASE("key F6 turns the environment off and on")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine);
    REQUIRE(engine->settings().graphics.environment);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F6) == "Environment (sky lighting and background): off");
    CHECK_FALSE(engine->settings().graphics.environment);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F6) == "Environment (sky lighting and background): on");
}

TEST_CASE("key 9 shows and hides the debug shapes")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine);
    REQUIRE(engine->settings().developer.debugDraw);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num9) == "Debug shapes: off");
    CHECK_FALSE(engine->debug().enabled());
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num9) == "Debug shapes: on");
    CHECK(engine->debug().enabled());
}

TEST_CASE("key 7 cycles the anti-aliasing through the supported counts")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine);
    REQUIRE(engine->settings().graphics.msaa == 1);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num7) == "Anti-aliasing: 2x");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num7) == "Anti-aliasing: 4x");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num7) == "Anti-aliasing: 8x");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num7) == "Anti-aliasing: off"); // around again
    CHECK(engine->settings().graphics.msaa == 1);
}

TEST_CASE("keys F8, F10 and F11 turn temporal anti-aliasing, motion blur and reflections on and off")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine);
    REQUIRE_FALSE(engine->settings().graphics.taa);
    REQUIRE_FALSE(engine->settings().graphics.motionBlur);
    REQUIRE_FALSE(engine->settings().graphics.ssr);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F8) == "Temporal anti-aliasing: on");
    CHECK(engine->settings().graphics.taa);
    CHECK_FALSE(engine->settings().graphics.motionBlur); // each key changes its own setting
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F10) == "Motion blur: on");
    CHECK(engine->settings().graphics.motionBlur);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F11) == "Reflections: on");
    CHECK(engine->settings().graphics.ssr);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F8) == "Temporal anti-aliasing: off");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F10) == "Motion blur: off");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F11) == "Reflections: off");
    CHECK_FALSE(engine->settings().graphics.taa);
    CHECK_FALSE(engine->settings().graphics.motionBlur);
    CHECK_FALSE(engine->settings().graphics.ssr);
}

TEST_CASE("key F4 turns the ambient occlusion on and off")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine);
    REQUIRE_FALSE(engine->settings().graphics.ssao);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F4) == "Ambient occlusion: on");
    CHECK(engine->settings().graphics.ssao);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F4) == "Ambient occlusion: off");
    CHECK_FALSE(engine->settings().graphics.ssao);
}

TEST_CASE("key F2 turns the global illumination on and off")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine);
    REQUIRE_FALSE(engine->settings().graphics.ssgi);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F2) == "Global illumination: on");
    CHECK(engine->settings().graphics.ssgi);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F2) == "Global illumination: off");
    CHECK_FALSE(engine->settings().graphics.ssgi);
}

TEST_CASE("key F12 turns the fog off and on, and brings back the same fog")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine);
    // A scene without fog (nothing has built the arena): the first press brings the arena's fog.
    REQUIRE(engine->scene().fog().density == 0.0f);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F12) == "Fog: on");
    CHECK(engine->scene().fog() == World::arenaFog());
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F12) == "Fog: off");
    CHECK(engine->scene().fog().density == 0.0f);
    // A fog of the game's own, turned off and on, comes back as it was.
    Lens::Fog mist;
    mist.density = 0.2f;
    mist.start = 1.0f;
    engine->scene().setFog(mist);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F12) == "Fog: off");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F12) == "Fog: on");
    CHECK(engine->scene().fog() == mist);
}

TEST_CASE("key 5 changes the anisotropy ceiling of the engine")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine);
    REQUIRE(engine->settings().graphics.anisotropy == doctest::Approx(16.0f));

    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num5) == "Anisotropy ceiling: 1x");
    CHECK(engine->settings().graphics.anisotropy == doctest::Approx(1.0f));
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num5) == "Anisotropy ceiling: 4x");
    CHECK(engine->settings().graphics.anisotropy == doctest::Approx(4.0f));
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num5) == "Anisotropy ceiling: 16x");
}

TEST_CASE("keys 3 and 4 say so when the machine cannot change vsync or the window mode")
{
    auto engine = makeEngine(); // headless: no window, only one vsync mode
    SettingsKeys keys(*engine);

    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num3) == "Vsync: on"); // the only mode there is
    CHECK(engine->settings().graphics.vsync == Lens::VsyncMode::On);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num4).find("no window") != std::string::npos);
}

TEST_CASE("a frame without a settings key says nothing, and other keys are ignored")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine);
    CHECK(keys.update().empty());
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::W).empty());
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Space).empty()); // not a setting in this game
}

TEST_CASE("F5 saves the settings and F9 brings them back")
{
    const auto file = (std::filesystem::temp_directory_path() / "collector_test_settings.json").string();
    std::filesystem::remove(file);

    auto engine = makeEngine(true, file);
    SettingsKeys keys(*engine);

    pressSettingsKey(*engine, keys, Lens::Key::Num5);                  // 16 -> 1
    pressSettingsKey(*engine, keys, Lens::Key::Num5);                  // 1 -> 4
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F5).find("saved") != std::string::npos);
    CHECK(std::filesystem::exists(file));

    pressSettingsKey(*engine, keys, Lens::Key::Num5);                  // 4 -> 16
    REQUIRE(engine->settings().graphics.anisotropy == doctest::Approx(16.0f));
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F9).find("loaded") != std::string::npos);
    CHECK(engine->settings().graphics.anisotropy == doctest::Approx(4.0f)); // back to what was saved

    std::filesystem::remove(file);
}

TEST_CASE("loading settings that are not there, or saving without a file, is explained")
{
    auto engine = makeEngine(); // no settings file
    SettingsKeys noFile(*engine);
    CHECK(pressSettingsKey(*engine, noFile, Lens::Key::F5).find("no settings file") != std::string::npos);
    CHECK(pressSettingsKey(*engine, noFile, Lens::Key::F9).find("no settings file") != std::string::npos);

    auto other = makeEngine(true, "/definitely/not/here/settings.json");
    SettingsKeys missing(*other);
    const std::string said = pressSettingsKey(*other, missing, Lens::Key::F9);
    CHECK(said.find("not loaded") != std::string::npos);
    CHECK(said.find("settings.json") != std::string::npos);
    CHECK(pressSettingsKey(*other, missing, Lens::Key::F5).find("not saved") != std::string::npos);
}

TEST_CASE("F7 cycles the master volume")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F7) == "Volume: 0%");
    CHECK(engine->settings().audio.master == doctest::Approx(0.0f));
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F7) == "Volume: 25%");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F7) == "Volume: 50%");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F7) == "Volume: 75%");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F7) == "Volume: 100%");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::F7) == "Volume: 0%");
}

TEST_CASE("the volume steps go up to full and around, from any value")
{
    CHECK(SettingsKeys::nextVolume(1.0f) == doctest::Approx(0.0f));
    CHECK(SettingsKeys::nextVolume(0.0f) == doctest::Approx(0.25f));
    CHECK(SettingsKeys::nextVolume(0.3f) == doctest::Approx(0.5f));
    CHECK(SettingsKeys::nextVolume(0.99f) == doctest::Approx(1.0f));
}

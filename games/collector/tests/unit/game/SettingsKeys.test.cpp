// Tests of Collector's SettingsKeys.
#include <doctest/doctest.h>

#include "game/SettingsKeys.hpp"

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
    SettingsKeys keys(*engine, "");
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
    SettingsKeys keys(*engine, "");
    CHECK(engine->settings().developer.overlayScale == doctest::Approx(1.0f));
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num6) == "Overlay size: 1.5x");
    CHECK(engine->settings().developer.overlayScale == doctest::Approx(1.5f));
}

TEST_CASE("key 9 shows and hides the debug shapes")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine, "");
    REQUIRE(engine->settings().developer.debugDraw);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num9) == "Debug shapes: off");
    CHECK_FALSE(engine->debug().enabled());
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num9) == "Debug shapes: on");
    CHECK(engine->debug().enabled());
}

TEST_CASE("key 7 cycles the anti-aliasing through the supported counts")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine, "");
    REQUIRE(engine->settings().graphics.msaa == 1);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num7) == "Anti-aliasing: 2x");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num7) == "Anti-aliasing: 4x");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num7) == "Anti-aliasing: 8x");
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num7) == "Anti-aliasing: off"); // around again
    CHECK(engine->settings().graphics.msaa == 1);
}

TEST_CASE("key 5 changes the anisotropy ceiling of the engine")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine, "");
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
    SettingsKeys keys(*engine, "");

    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num3) == "Vsync: on"); // the only mode there is
    CHECK(engine->settings().graphics.vsync == Lens::VsyncMode::On);
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num4).find("no window") != std::string::npos);
}

TEST_CASE("a frame without a settings key says nothing, and other keys are ignored")
{
    auto engine = makeEngine();
    SettingsKeys keys(*engine, "");
    CHECK(keys.update().empty());
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::W).empty());
    CHECK(pressSettingsKey(*engine, keys, Lens::Key::Num1).empty()); // 1 and 2 are not settings in this game
}

TEST_CASE("F5 saves the settings and F9 brings them back")
{
    const auto file = (std::filesystem::temp_directory_path() / "collector_test_settings.json").string();
    std::filesystem::remove(file);

    auto engine = makeEngine();
    SettingsKeys keys(*engine, file);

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
    auto engine = makeEngine();

    SettingsKeys noFile(*engine, "");
    CHECK(pressSettingsKey(*engine, noFile, Lens::Key::F5).find("no settings file") != std::string::npos);
    CHECK(pressSettingsKey(*engine, noFile, Lens::Key::F9).find("no settings file") != std::string::npos);

    SettingsKeys missing(*engine, "/definitely/not/here/settings.json");
    const std::string said = pressSettingsKey(*engine, missing, Lens::Key::F9);
    CHECK(said.find("not loaded") != std::string::npos);
    CHECK(said.find("settings.json") != std::string::npos);
    CHECK(pressSettingsKey(*engine, missing, Lens::Key::F5).find("not saved") != std::string::npos);
}

TEST_CASE("the settings file of the game is in the user's settings folder, not the current folder")
{
    const std::string file = userSettingsFile("collector_test_unused.json");
    CHECK(std::filesystem::path(file).is_absolute());
    CHECK(std::filesystem::path(file).filename() == "collector_test_unused.json");
    CHECK(std::filesystem::exists(std::filesystem::path(file).parent_path())); // the folder was created
    CHECK(std::filesystem::path(file).parent_path() != std::filesystem::current_path());
}

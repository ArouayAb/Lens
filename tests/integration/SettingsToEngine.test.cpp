// Integration: settings files, the engine's limits for the machine, and what the developer tools do with them.
#include <doctest/doctest.h>

#include <filesystem>
#include <lens/app/Settings.hpp>
#include "engine/runtime/EngineImpl.hpp"
#include "data/TestResources.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

TEST_CASE("settings saved by one run start the next: written, read, limited to the machine, and in effect")
{
    EngineSettings saved;
    saved.graphics.anisotropy = 8.0f;
    saved.graphics.msaa = 4;
    saved.developer.enabled = true;
    saved.developer.debugDraw = false;
    const auto path = std::filesystem::temp_directory_path() / uniqueName("lens_integration_settings.json");
    REQUIRE(saveSettings(saved, path.string().c_str()));

    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    REQUIRE(loadSettings(path.string().c_str(), &config.settings));
    std::filesystem::remove(path);

    EngineImpl engine(config);
    CHECK(engine.settings().graphics.anisotropy == 8.0f);
    CHECK(engine.settings().graphics.msaa == 4);   // the null device supports every count
    CHECK(engine.settings().developer.enabled);
    CHECK_FALSE(engine.debug().enabled());         // the developer tools are on, but debug drawing was switched off
}

TEST_CASE("a settings file asking for more than the machine has is limited when the engine starts, never an error")
{
    const auto path = writeTempFile("lens_integration_greedy.json",
                                    R"({ "version": 1, "graphics": { "anisotropy": 99, "msaa": 3, "vsync": "off", "windowMode": "fullscreen", "windowSize": [1, 1] } })");
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    REQUIRE(loadSettings(path.string().c_str(), &config.settings));
    std::filesystem::remove(path);

    EngineImpl engine(config); // no window: no pacing choice, no window mode
    CHECK(engine.settings().graphics.anisotropy == 16.0f);
    CHECK(engine.settings().graphics.msaa != 3);
    CHECK(engine.settings().graphics.vsync == VsyncMode::On);
    CHECK(engine.settings().graphics.windowMode == WindowMode::Windowed);
    CHECK(engine.settings().graphics.windowSize.width >= 100); // a size is kept within sensible bounds
}

TEST_CASE("applying settings later is limited the same way, and says it adjusted")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    EngineImpl engine(config);

    EngineSettings wanted = engine.settings();
    wanted.graphics.msaa = 2;
    wanted.graphics.anisotropy = 4.0f;
    ApplyResult result = engine.applySettings(wanted);
    CHECK(result.applied);
    CHECK_FALSE(result.adjusted);

    wanted.graphics.msaa = 5;
    result = engine.applySettings(wanted);
    CHECK(result.adjusted);
    CHECK(engine.settings().graphics.msaa != 5);
}

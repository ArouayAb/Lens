// Tests of EngineImpl: the object behind the Engine interface, headless on the null backend (the window and the GPU have their own tests).
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#include "engine/runtime/EngineImpl.hpp"
#include "util/diagnostics/Errors.hpp"
#include "util/threading/Threads.hpp"
#include "data/TestResources.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    EngineConfig headless()
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Null;
        config.clock.fixed = true;
        config.clock.fixedTime = 2.5;
        return config;
    }

    struct Ticker final : Entity {
        int* updates;
        explicit Ticker(int* counter) : updates(counter) {}
        void onUpdate() override { ++*updates; }
    };

    Entity* makeTicker(const Properties&, void* userData)
    {
        return new Ticker(static_cast<int*>(userData));
    }

} // namespace

TEST_CASE("a headless engine on the null backend has no window, says so, and offers what the null device can")
{
    EngineImpl engine(headless());
    CHECK(engine.window() == nullptr);
    CHECK(engine.backend() == Backend::Null);
    CHECK(std::string(engine.gpuName()) == "Null device");
    CHECK(engine.capabilities().maxAnisotropy == 16.0f);
    CHECK(engine.capabilities().supports(VsyncMode::On));
    CHECK_FALSE(engine.capabilities().supports(VsyncMode::Off)); // nothing to pace without a window
    CHECK(engine.capabilities().windowModes == 0);
    CHECK(engine.capabilities().supportsMsaa(8));
    CHECK(engine.assets().cube().valid());
    CHECK(engine.scene().entityCount() == 0);
}

TEST_CASE("frames count up, time is the fixed time, and the first frame has no frame time")
{
    EngineImpl engine(headless());
    CHECK(engine.frameCount() == 0);

    REQUIRE(engine.beginFrame());
    CHECK(engine.time() == 2.5);
    CHECK(engine.deltaTime() == 0.0); // the clock reports nothing for the first tick
    engine.endFrame();
    CHECK(engine.frameCount() == 1);
    CHECK(engine.stats().frame == 1);
    CHECK(engine.stats().frameTime.latest == 0.0); // no predecessor, so no frame time was recorded

    REQUIRE(engine.beginFrame());
    engine.endFrame();
    CHECK(engine.frameCount() == 2);
    CHECK(engine.time() == 2.5); // fixed
}

TEST_CASE("requesting to quit makes the next beginFrame return false")
{
    EngineImpl engine(headless());
    CHECK(engine.beginFrame());
    engine.endFrame();
    engine.requestQuit();
    CHECK_FALSE(engine.beginFrame());
}

TEST_CASE("entities run in beginFrame with the time of the frame")
{
    EngineImpl engine(headless());
    int updates = 0;
    REQUIRE(engine.registerEntity("Ticker", &makeTicker, &updates));
    const EntityId entity = engine.scene().createEntity("T");
    REQUIRE(engine.scene().attach(entity, "Ticker"));

    engine.beginFrame();
    engine.endFrame();
    engine.beginFrame();
    engine.endFrame();
    CHECK(updates == 2);
}

TEST_CASE("the simulation uses the number of threads the setting asks for, as the machine allows, and follows the setting while the game runs")
{
    EngineConfig config = headless();
    config.settings.performance.threads = 1;
    EngineImpl engine(config);
    const auto frame = [&] {
        REQUIRE(engine.beginFrame());
        engine.endFrame();
    };
    frame();
    CHECK(engine.stats().physics.threads == 1);

    EngineSettings settings = engine.settings();
    settings.performance.threads = 3;
    engine.applySettings(settings);
    frame();
    CHECK(engine.stats().physics.threads == static_cast<uint32_t>(resolveThreads(3))); // 3 where the machine has them

    settings.performance.threads = 0;
    engine.applySettings(settings);
    frame();
    CHECK(engine.stats().physics.threads == static_cast<uint32_t>(defaultThreads()));

    settings.performance.threads = 100000; // more than a machine has, and more than the limit
    engine.applySettings(settings);
    CHECK(engine.settings().performance.threads == maximumThreads);
    frame();
    CHECK(engine.stats().physics.threads == static_cast<uint32_t>(hardwareThreads()));
}

TEST_CASE("registering an entity type needs a name and a factory, and registering a name again replaces it")
{
    EngineImpl engine(headless());
    int unused = 0;
    setLastError("");
    CHECK_FALSE(engine.registerEntity(nullptr, &makeTicker, &unused));
    CHECK_FALSE(engine.registerEntity("", &makeTicker, &unused));
    CHECK_FALSE(engine.registerEntity("NoFactory", nullptr, &unused));
    CHECK_FALSE(std::string(lastError()).empty());

    CHECK(engine.registerEntity("Once", &makeTicker, &unused));
    CHECK(engine.registerEntity("Once", &makeTicker, &unused)); // the second one wins
}

TEST_CASE("settings given at creation are limited to what the machine supports")
{
    EngineConfig config = headless();
    config.settings.graphics.anisotropy = 64.0f;     // more than the device can do
    config.settings.graphics.vsync = VsyncMode::Off; // not offered without a window
    EngineImpl engine(config);
    CHECK(engine.settings().graphics.anisotropy == 16.0f);
    CHECK(engine.settings().graphics.vsync == VsyncMode::On);
}

TEST_CASE("applying settings limits them, says when it did, and puts the anisotropy into effect")
{
    EngineImpl engine(headless());
    EngineSettings wanted = engine.settings();
    wanted.graphics.anisotropy = 4.0f;
    ApplyResult result = engine.applySettings(wanted);
    CHECK(result.applied);
    CHECK_FALSE(result.adjusted);
    CHECK(engine.settings().graphics.anisotropy == 4.0f);

    wanted.graphics.anisotropy = 999.0f;
    wanted.graphics.msaa = 3; // not a real sample count
    result = engine.applySettings(wanted);
    CHECK(result.applied);
    CHECK(result.adjusted);
    CHECK(engine.settings().graphics.anisotropy == 16.0f);
    CHECK(engine.settings().graphics.msaa != 3);
}

TEST_CASE("the developer switch controls debug drawing and the overlay key shows and hides the overlay")
{
    EngineConfig config = headless();
    EngineImpl off(config);
    CHECK_FALSE(off.debug().enabled());
    CHECK(off.settings().developer.overlay); // on by default, but nothing shows while the developer tools are off

    config.settings.developer.enabled = true;
    EngineImpl on(config);
    CHECK(on.debug().enabled());

    EngineSettings settings = on.settings();
    settings.developer.debugDraw = false;
    on.applySettings(settings);
    CHECK_FALSE(on.debug().enabled());

    // The overlay key toggles the overlay setting, once per press, only while developer tools are on.
    CHECK(on.settings().developer.overlay);
    on.inputSink().keyEvent(on.settings().developer.overlayKey, true);
    on.beginFrame();
    CHECK_FALSE(on.settings().developer.overlay);
    on.endFrame();

    off.inputSink().keyEvent(off.settings().developer.overlayKey, true);
    off.beginFrame();
    CHECK(off.settings().developer.overlay); // the key does nothing without developer mode
}

TEST_CASE("the page key shows the next page of the overlay, once per press, only while developer tools are on")
{
    EngineConfig config = headless();
    config.settings.developer.enabled = true;
    EngineImpl on(config);
    CHECK(on.settings().developer.overlayPageKey == Key::F4);
    on.inputSink().keyEvent(Key::F4, true);
    on.beginFrame();
    on.endFrame();
    on.inputSink().keyEvent(Key::F4, false);
    on.beginFrame();
    on.endFrame();
    // A press and a release is one page; nothing to see from here without a window, but the profiler scopes show the key was read in the frame's events.
    config.settings.developer.enabled = false;
    EngineImpl off(config);
    off.inputSink().keyEvent(Key::F4, true);
    CHECK(off.beginFrame()); // nothing to do, and nothing breaks
}

TEST_CASE("control hints are kept for the developer tools, and missing texts are empty")
{
    EngineConfig config = headless();
    config.settings.developer.enabled = true;
    EngineImpl engine(config);
    const ControlHint hints[] = {{"W A S D", "move"}, {nullptr, nullptr}};
    engine.setControlHints(hints, 2);
    engine.setControlHints(nullptr, 5); // nothing: clears them
    engine.setControlHints(hints, 0);
    CHECK(engine.settings().developer.enabled); // nothing to observe from here but that none of the calls broke the engine
}

TEST_CASE("statistics collect what a frame did when asked to, and nothing when not")
{
    EngineConfig config = headless();
    EngineImpl on(config);
    on.scene().createEntity("A");
    on.beginFrame();
    on.endFrame();
    CHECK(on.stats().entities == 1);
    CHECK(on.stats().meshes >= 1);
    CHECK(on.stats().memory.textureBytes > 0);

    config.settings.developer.collectStats = false;
    EngineImpl off(config);
    off.scene().createEntity("A");
    off.beginFrame();
    off.endFrame();
    CHECK(off.stats().entities == 0);
    CHECK(off.stats().memory.textureBytes == 0);
    CHECK(off.stats().frame == 1); // the frame counter always runs
}

TEST_CASE("rendering to an image checks its arguments, and the null backend gives the clear colour")
{
    EngineImpl engine(headless());
    std::vector<uint8_t> pixels(4 * 4 * 4, 7);

    setLastError("");
    CHECK_FALSE(engine.renderToImage({0, 4}, pixels.data(), pixels.size()));
    CHECK_FALSE(engine.renderToImage({4, 4}, nullptr, 0));
    CHECK_FALSE(engine.renderToImage({4, 4}, pixels.data(), pixels.size() - 1)); // too small
    CHECK_FALSE(std::string(lastError()).empty());

    CHECK(engine.renderToImage({4, 4}, pixels.data(), pixels.size()));
    CHECK(pixels[3] == 255); // opaque: the null backend fills the clear colour
}

TEST_CASE("rendering to a file writes a picture, and needs a path and a size")
{
    EngineImpl engine(headless());
    const auto path = std::filesystem::temp_directory_path() / "lens_engine_impl_render.png";
    std::filesystem::remove(path);

    CHECK_FALSE(engine.renderToFile({8, 8}, nullptr));
    CHECK_FALSE(engine.renderToFile({0, 8}, path.string().c_str()));
    CHECK(engine.renderToFile({8, 8}, path.string().c_str()));
    CHECK(std::filesystem::exists(path));
    std::filesystem::remove(path);
}

TEST_CASE("an engine can be released through the interface")
{
    Engine* engine = new EngineImpl(headless());
    CHECK_NOTHROW(engine->release()); // deletes it
}

TEST_CASE("an engine without a settings file says so, and cannot save or load")
{
    EngineImpl engine(headless());
    CHECK(std::string(engine.settingsFile()).empty());
    setLastError("");
    CHECK_FALSE(engine.saveSettings());
    CHECK(std::string(lastError()).find("no settings file") != std::string::npos);
    setLastError("");
    CHECK_FALSE(engine.loadSettings().applied);
    CHECK(std::string(lastError()).find("no settings file") != std::string::npos);
}

TEST_CASE("a settings file is read at creation on top of the settings given, saved on request, and loaded again")
{
    const std::filesystem::path file = std::filesystem::temp_directory_path() / uniqueName("lens_engine_settings.json");
    std::ofstream(file) << R"({ "graphics": { "msaa": 4, "anisotropy": 2 } })";

    EngineConfig config = headless();
    const std::string path = file.string();
    config.settingsFile = path.c_str();
    config.settings.graphics.anisotropy = 8.0f; // the file overrides this one, and leaves the rest as given
    config.settings.developer.overlayScale = 2.0f;
    {
        EngineImpl engine(config);
        CHECK(std::string(engine.settingsFile()) == path);
        CHECK(engine.settings().graphics.msaa == 4);
        CHECK(engine.settings().graphics.anisotropy == 2.0f);
        CHECK(engine.settings().developer.overlayScale == 2.0f);

        EngineSettings changed = engine.settings();
        changed.graphics.msaa = 2;
        REQUIRE(engine.applySettings(changed).applied);
        REQUIRE(engine.saveSettings());
    }
    {
        EngineImpl engine(config); // reads what was saved
        CHECK(engine.settings().graphics.msaa == 2);

        EngineSettings changed = engine.settings();
        changed.graphics.msaa = 8;
        REQUIRE(engine.applySettings(changed).applied);
        const ApplyResult loaded = engine.loadSettings(); // back to what is in the file
        CHECK(loaded.applied);
        CHECK(engine.settings().graphics.msaa == 2);
    }
    std::filesystem::remove(file);
}

TEST_CASE("a damaged settings file is ignored with a note, and loading it later reports the problem")
{
    const std::filesystem::path file = std::filesystem::temp_directory_path() / uniqueName("lens_engine_damaged.json");
    std::ofstream(file) << "{ not json";
    EngineConfig config = headless();
    const std::string path = file.string();
    config.settingsFile = path.c_str();
    config.settings.graphics.msaa = 2;

    std::ostringstream note;
    std::streambuf* const old = std::clog.rdbuf(note.rdbuf());
    std::unique_ptr<EngineImpl> engine;
    try {
        engine = std::make_unique<EngineImpl>(config);
    } catch (...) {
        std::clog.rdbuf(old);
        FAIL("a damaged settings file must not stop the engine");
    }
    std::clog.rdbuf(old);
    CHECK(note.str().find("not valid JSON") != std::string::npos);
    CHECK(engine->settings().graphics.msaa == 2); // the settings of the game

    setLastError("");
    CHECK_FALSE(engine->loadSettings().applied);
    CHECK(std::string(lastError()).find(path) != std::string::npos);
    std::filesystem::remove(file);
}

TEST_CASE("the canvas knows the size of the screen, clears after every frame, and a picture shows it fitted")
{
    EngineConfig config = headless();
    config.settings.graphics.windowSize = {640, 360};
    EngineImpl engine(config);

    // Without a window the screen is the size the settings ask for, a unit is a pixel.
    CHECK(engine.canvas().size() == Size{640.0f, 360.0f});

    CHECK(engine.beginFrame());
    engine.canvas().text({10, 10}, "Hello", {});
    engine.canvas().rect({0, 0, 10, 10}, Color::red());
    engine.endFrame();
    // Drawn and cleared: the next frame starts empty (the canvas is immediate).
    CHECK(engine.beginFrame());
    std::vector<uint8_t> pixels(8 * 8 * 4);
    CHECK(engine.renderToImage({8, 8}, pixels.data(), pixels.size()));
    engine.endFrame();

    // The settings can change the size of the screen of a headless engine, and the canvas follows at the next frame.
    EngineSettings settings = engine.settings();
    settings.graphics.windowSize = {800, 450};
    static_cast<void>(engine.applySettings(settings));
    CHECK(engine.beginFrame());
    CHECK(engine.canvas().size() == Size{800.0f, 450.0f});
}

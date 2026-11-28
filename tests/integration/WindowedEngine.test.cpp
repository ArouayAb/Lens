// Integration: the whole engine with a real window (never shown) and a real GPU: events, the target, the settings and the developer tools.
#include <doctest/doctest.h>

#include <GLFW/glfw3.h>
#include <string>
#include "engine/runtime/EngineImpl.hpp"
#include "data/TestResources.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    // A windowed engine on Vulkan whose window stays invisible; null where there is no display or GPU.
    std::unique_ptr<EngineImpl> windowedEngine(EngineSettings settings = {})
    {
        if (glfwInit() != GLFW_TRUE) return nullptr;
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE); // stays set: the engine's window opens while GLFW is already initialised
        EngineConfig config;
        config.window.title = "integration";
        config.device.backend = Backend::Vulkan;
        settings.graphics.windowSize = {320, 200};
        config.settings = settings;
        try {
            return std::make_unique<EngineImpl>(config);
        } catch (const std::exception& error) {
            MESSAGE("No display and GPU for a window, test skipped: ", error.what());
            glfwTerminate();
            return nullptr;
        }
    }

    void frames(EngineImpl& engine, int count)
    {
        for (int i = 0; i < count; ++i) {
            REQUIRE(engine.beginFrame());
            engine.endFrame();
        }
    }

} // namespace

TEST_CASE("a windowed engine has a window, runs frames, and counts what it drew")
{
    auto engine = windowedEngine();
    if (!engine) return;
    REQUIRE(engine->window() != nullptr);
    CHECK(std::string(engine->window()->title()) == "integration");
    CHECK(engine->backend() == Backend::Vulkan);
    CHECK(engine->capabilities().supports(VsyncMode::On));
    CHECK(engine->capabilities().supports(WindowMode::Windowed));

    engine->scene().loadFile(demoScene);
    frames(*engine, 5);
    CHECK(engine->frameCount() == 5);
    CHECK(engine->stats().drawCalls == 1); // the three objects share a mesh and a material: one instanced draw
    CHECK(engine->stats().triangles == 3 * 12);
    CHECK(engine->stats().entities == 5); // three objects, the camera and the sun
}

TEST_CASE("closing the window ends the frame loop")
{
    auto engine = windowedEngine();
    if (!engine) return;
    frames(*engine, 2);
    engine->window()->requestClose();
    CHECK_FALSE(engine->beginFrame());
}

TEST_CASE("the developer tools put the controls in the window title, and take them away again")
{
    EngineSettings tools;
    tools.developer.enabled = true;
    auto engine = windowedEngine(tools);
    if (!engine) return;
    const ControlHint hints[] = {{"W A S D", "move"}};
    engine->setControlHints(hints, 1);
    CHECK(std::string(engine->window()->title()).find("[W A S D] move") != std::string::npos);
    CHECK(std::string(engine->window()->title()).find("[F3] overlay") != std::string::npos);

    EngineSettings off = engine->settings();
    off.developer.enabled = false;
    engine->applySettings(off);
    CHECK(std::string(engine->window()->title()) == "integration");
}

TEST_CASE("settings applied to a windowed engine reach the window and the target")
{
    auto engine = windowedEngine();
    if (!engine) return;
    EngineSettings wanted = engine->settings();

    wanted.graphics.windowSize = {400, 300};
    CHECK(engine->applySettings(wanted).applied);
    frames(*engine, 1); // a frame polls the window's events
    CHECK(engine->window()->size().width == 400);

    wanted.graphics.vsync = engine->capabilities().supports(VsyncMode::Off) ? VsyncMode::Off : VsyncMode::On;
    engine->applySettings(wanted);
    frames(*engine, 2);
    CHECK(engine->settings().graphics.vsync == wanted.graphics.vsync);

    wanted.graphics.windowMode = WindowMode::Borderless;
    engine->applySettings(wanted);
    frames(*engine, 1);
    CHECK(engine->window()->mode() == WindowMode::Borderless);
    frames(*engine, 2);
    wanted.graphics.windowMode = WindowMode::Windowed;
    engine->applySettings(wanted);
    frames(*engine, 2);
    CHECK(engine->window()->mode() == WindowMode::Windowed);
}

TEST_CASE("the frame rate can be shown in the title once a second")
{
    if (glfwInit() != GLFW_TRUE) return;
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    EngineConfig config;
    config.window.title = "rate";
    config.device.backend = Backend::Vulkan;
    config.settings.developer.frameRateInTitle = true;
    std::unique_ptr<EngineImpl> engine;
    try {
        engine = std::make_unique<EngineImpl>(config);
    } catch (const std::exception&) {
        glfwTerminate();
        return;
    }
    for (int i = 0; i < 100 && std::string(engine->window()->title()).find("FPS") == std::string::npos; ++i) {
        REQUIRE(engine->beginFrame());
        engine->endFrame();
        glfwWaitEventsTimeout(0.02); // give a second a chance to pass
    }
    CHECK(std::string(engine->window()->title()).find("FPS") != std::string::npos);
}

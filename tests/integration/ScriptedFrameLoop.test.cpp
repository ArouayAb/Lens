// Integration: the frame loop with scripts, the scene and the null renderer, driven by exact times.
#include <doctest/doctest.h>

#include "engine/EngineImpl.hpp"
#include "TestResources.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    EngineConfig atTime(double time)
    {
        EngineConfig config;
        config.headless = true;
        config.backend = Backend::Null;
        config.useFixedTime = true;
        config.fixedTime = time;
        return config;
    }

    // Removes its own entity the first time it runs, through the safe call.
    struct Vanish final : Script {
        void onUpdate(ScriptContext& context) override { context.scene.destroyLater(context.self); }
    };

    Script* makeVanish(const ScriptParams&, void*)
    {
        return new Vanish;
    }

} // namespace

TEST_CASE("a scene file's scripts move its entities as a function of the frame's time")
{
    EngineImpl engine(atTime(2.0));
    REQUIRE(engine.scene().loadFile(demoScene) > 0);
    const Entity cube = engine.scene().find("Spinning cube");
    REQUIRE(cube != NullEntity);

    REQUIRE(engine.beginFrame());
    const Quat after = engine.scene().transform(cube).rotation;
    engine.endFrame();

    // Time does not move on in a fixed-time engine, so another frame gives exactly the same place.
    REQUIRE(engine.beginFrame());
    CHECK(engine.scene().transform(cube).rotation == after);
    engine.endFrame();

    EngineImpl earlier(atTime(0.5));
    earlier.scene().loadFile(demoScene);
    REQUIRE(earlier.beginFrame());
    CHECK_FALSE(earlier.scene().transform(earlier.scene().find("Spinning cube")).rotation == after);
}

TEST_CASE("an entity that removes itself from its own script is gone once all scripts have run, and the rest keep running")
{
    EngineImpl engine(atTime(1.0));
    REQUIRE(engine.registerScript("Vanish", &makeVanish, nullptr));
    engine.scene().loadFile(demoScene);
    const Entity doomed = engine.scene().createEntity("Doomed");
    REQUIRE(engine.scene().addScript(doomed, "Vanish"));
    const size_t before = engine.scene().entityCount();

    REQUIRE(engine.beginFrame());
    // The script asked for its removal while it ran; it happens when every script of the frame has run, still inside beginFrame.
    CHECK_FALSE(engine.scene().exists(doomed));
    CHECK(engine.scene().entityCount() == before - 1);
    CHECK(engine.scene().find("Spinning cube") != NullEntity); // the other scripts ran, and nothing else was touched
    engine.endFrame();
}

TEST_CASE("input events reach the scripts in the frame they happen, and are forgotten at its end")
{
    EngineImpl engine(atTime(1.0));
    int presses = 0;
    struct Counter final : Script {
        int* presses;
        explicit Counter(int* counter) : presses(counter) {}
        void onUpdate(ScriptContext& context) override { if (context.input.wasPressed(Key::Space)) ++*presses; }
    };
    REQUIRE(engine.registerScript("Counter", [](const ScriptParams&, void* data) -> Script* { return new Counter(static_cast<int*>(data)); }, &presses));
    const Entity listener = engine.scene().createEntity("Listener");
    REQUIRE(engine.scene().addScript(listener, "Counter"));

    engine.inputSink().keyEvent(Key::Space, true);
    REQUIRE(engine.beginFrame());
    engine.endFrame();
    CHECK(presses == 1);
    REQUIRE(engine.beginFrame());
    engine.endFrame();
    CHECK(presses == 1); // still held, but only the frame it went down counts
}

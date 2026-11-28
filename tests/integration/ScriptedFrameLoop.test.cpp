// Integration: the frame loop with entities, the scene and the null renderer, driven by exact times.
#include <doctest/doctest.h>

#include "engine/runtime/EngineImpl.hpp"
#include "data/TestResources.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    EngineConfig atTime(double time)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Null;
        config.clock.fixed = true;
        config.clock.fixedTime = time;
        return config;
    }

    // Removes its own entity the first time it runs, through the safe call.
    struct Vanish final : Entity {
        void onUpdate() override { destroy(); }
    };

    Entity* makeVanish(const Properties&, void*)
    {
        return new Vanish;
    }

} // namespace

TEST_CASE("a scene file's entity types move its entities as a function of the frame's time")
{
    EngineImpl engine(atTime(2.0));
    REQUIRE(engine.scene().loadFile(demoScene) > 0);
    const EntityId cube = engine.scene().find("Spinning cube");
    REQUIRE(cube != NullEntityId);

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

TEST_CASE("an entity that removes itself from its own hook is gone once all entities have run, and the rest keep running")
{
    EngineImpl engine(atTime(1.0));
    REQUIRE(engine.registerEntity("Vanish", &makeVanish, nullptr));
    engine.scene().loadFile(demoScene);
    const EntityId doomed = engine.scene().createEntity("Doomed");
    REQUIRE(engine.scene().attach(doomed, "Vanish"));
    const size_t before = engine.scene().entityCount();

    REQUIRE(engine.beginFrame());
    // The entity asked for its removal while it ran; it happens when every entity of the frame has run, still inside beginFrame.
    CHECK_FALSE(engine.scene().exists(doomed));
    CHECK(engine.scene().entityCount() == before - 1);
    CHECK(engine.scene().find("Spinning cube") != NullEntityId); // the other entities ran, and nothing else was touched
    engine.endFrame();
}

TEST_CASE("input events reach the entities in the frame they happen, and are forgotten at its end")
{
    EngineImpl engine(atTime(1.0));
    int presses = 0;
    struct Counter final : Entity {
        int* presses;
        explicit Counter(int* counter) : presses(counter) {}
        void onUpdate() override { if (input().wasPressed(Key::Space)) ++*presses; }
    };
    REQUIRE(engine.registerEntity("Counter", [](const Properties&, void* data) -> Entity* { return new Counter(static_cast<int*>(data)); }, &presses));
    const EntityId listener = engine.scene().createEntity("Listener");
    REQUIRE(engine.scene().attach(listener, "Counter"));

    engine.inputSink().keyEvent(Key::Space, true);
    REQUIRE(engine.beginFrame());
    engine.endFrame();
    CHECK(presses == 1);
    REQUIRE(engine.beginFrame());
    engine.endFrame();
    CHECK(presses == 1); // still held, but only the frame it went down counts
}

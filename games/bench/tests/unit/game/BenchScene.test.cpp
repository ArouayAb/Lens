// Tests of what a scene is given: the context that remembers what it made, and the clock.
#include <doctest/doctest.h>

#include "BenchScene.hpp"
#include "BenchSupport.hpp"

using namespace Bench;
using namespace BenchTest;

TEST_CASE("a frame of a scene is a sixtieth of a second")
{
    CHECK(frameSeconds == doctest::Approx(1.0 / 60.0));
}

TEST_CASE("the context removes what the scene kept when it is cleared, and entities that went already are no trouble")
{
    auto engine = makeEngine();
    Options options;
    SceneContext context(*engine, options);
    const Lens::EntityId a = context.keep(engine->scene().create("A"));
    const Lens::EntityId b = engine->scene().create("B");
    const Lens::EntityId c = engine->scene().create("C");
    context.keep({b, c});
    CHECK(context.spawned().size() == 3);
    engine->scene().destroy(b); // the scene's own business
    context.clear();
    CHECK_FALSE(engine->scene().exists(a));
    CHECK_FALSE(engine->scene().exists(c));
    CHECK(context.spawned().empty());
    context.clear(); // twice: nothing to do
}

TEST_CASE("the same seed gives the same numbers, another seed other ones")
{
    auto engine = makeEngine();
    Options seven;
    seven.seed = 7;
    Options eight;
    eight.seed = 8;
    SceneContext one(*engine, seven);
    SceneContext two(*engine, seven);
    SceneContext other(*engine, eight);
    const unsigned first = one.random()();
    CHECK(two.random()() == first);
    CHECK(other.random()() != first);
    CHECK(&one.engine() == engine.get());
    CHECK(one.options().seed == 7);
}

TEST_CASE("a context has a camera path when the scene sets one")
{
    auto engine = makeEngine();
    Options options;
    SceneContext context(*engine, options);
    CHECK(context.cameraPath() == nullptr);
    context.setCameraPath(CameraPath({{0.0f, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}, 50.0f}, {3.0f, {3.0f, 0.0f, 0.0f}, {0.0f, 0.0f, -1.0f}, 50.0f}}));
    REQUIRE(context.cameraPath() != nullptr);
    CHECK(context.cameraPath()->duration() == doctest::Approx(3.0f));
}

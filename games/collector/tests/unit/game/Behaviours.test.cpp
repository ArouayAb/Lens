// Tests of Collector's Behaviours.
#include <doctest/doctest.h>

#include "game/Behaviours.hpp"

#include "CollectorSupport.hpp"

using namespace Collector;
using namespace CollectorTest;

TEST_CASE("the keys move the player, and it stops at the wall")
{
    auto engine = makeEngine();
    RoundConfig config;
    const Round game(*engine, config);
    const Lens::Vec3 start = engine->scene().transform(game.world().player()).position;

    engine->inputSink().keyEvent(Lens::Key::D, true); // right
    runFrames(*engine, 5);
    const Lens::Vec3 moved = engine->scene().transform(game.world().player()).position;
    CHECK(moved.x > start.x);
    CHECK(moved.z == doctest::Approx(start.z));

    engine->inputSink().keyEvent(Lens::Key::D, false);
    runFrames(*engine, 2);
    CHECK(engine->scene().transform(game.world().player()).position.x == doctest::Approx(moved.x)); // stopped

    // Far outside: the controller must put it back at the wall.
    engine->scene().transform(game.world().player()).position.x = 100.0f;
    engine->inputSink().keyEvent(Lens::Key::D, true);
    runFrames(*engine, 2);
    CHECK(engine->scene().transform(game.world().player()).position.x == doctest::Approx(9.0f - World::playerRadius));
}

TEST_CASE("the move direction from the keys is normalized and opposite keys cancel")
{
    auto engine = makeEngine();
    Lens::InputSink& sink = engine->inputSink();
    CHECK(Lens::length(readMoveDirection(engine->input())) == 0.0f);

    sink.keyEvent(Lens::Key::W, true);
    sink.keyEvent(Lens::Key::D, true);
    const Lens::Vec2 diagonal = readMoveDirection(engine->input());
    CHECK(Lens::length(diagonal) == doctest::Approx(1.0f)); // not faster on the diagonal
    CHECK(diagonal.y < 0.0f);                               // W is away from the camera (-Z)
    CHECK(diagonal.x > 0.0f);

    sink.keyEvent(Lens::Key::S, true); // W and S together
    sink.keyEvent(Lens::Key::W, true);
    sink.keyEvent(Lens::Key::D, false);
    CHECK(Lens::length(readMoveDirection(engine->input())) == 0.0f);
}

TEST_CASE("hazards and coins move on their own while frames pass")
{
    auto engine = makeEngine();
    RoundConfig config;
    const Round game(*engine, config);
    const Lens::Vec3 hazardBefore = engine->scene().transform(game.world().hazards()[0]).position;
    const float coinHeightBefore = engine->scene().transform(game.world().coins()[0]).position.y;

    runFrames(*engine, 10);
    CHECK(engine->scene().transform(game.world().hazards()[0]).position != hazardBefore);
    CHECK(engine->scene().transform(game.world().coins()[0]).position.y != coinHeightBefore);
}

TEST_CASE("an attached entity follows its parent, with its own offset on top")
{
    auto engine = makeEngine();
    Lens::Scene& scene = engine->scene();
    const Lens::EntityId parent = scene.create("Parent");
    const Lens::EntityId child = scene.create("Child");
    Lens::Transform local;
    local.position = {1.0f, 0.0f, 0.0f};
    local.scale = {2.0f, 2.0f, 2.0f};
    scene.attach<Attached>(child, parent, local);

    scene.transform(parent).position = {0.0f, 3.0f, 0.0f};
    scene.transform(parent).rotation = Lens::Quat::angleAxis(Lens::Angle::degrees(90.0f), Lens::Vec3::unitY());
    runFrames(*engine, 2);

    // A quarter turn about Y takes +x to -z; the child is one unit along the parent's x axis.
    const Lens::Transform& result = scene.transform(child);
    CHECK(result.position.x == doctest::Approx(0.0f).epsilon(1e-4).scale(1.0));
    CHECK(result.position.y == doctest::Approx(3.0f));
    CHECK(result.position.z == doctest::Approx(-1.0f));
    CHECK(result.scale.x == doctest::Approx(2.0f));

    // When the parent is gone the child stays where it was, and nothing crashes.
    scene.destroy(parent);
    CHECK_NOTHROW(runFrames(*engine, 2));
}

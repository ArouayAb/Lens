// Tests of Collector's Behaviours.
#include <doctest/doctest.h>

#include "game/Behaviours.hpp"
#include "game/Controls.hpp"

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

    // Walking at the wall: the player stops with its edge at the wall's face (the engine's Physics::move), not with its middle.
    engine->scene().transform(game.world().player()).position.x = 8.0f;
    engine->inputSink().keyEvent(Lens::Key::D, true);
    runFrames(*engine, 40);
    CHECK(engine->scene().transform(game.world().player()).position.x == doctest::Approx(9.0f - World::playerRadius).epsilon(0.002));

    // Pushed into the wall (a diagonal walk along it) it slides: the way along the wall is still free.
    const float z = engine->scene().transform(game.world().player()).position.z;
    engine->inputSink().keyEvent(Lens::Key::S, true); // towards the camera: +z, along the east wall
    runFrames(*engine, 10);
    CHECK(engine->scene().transform(game.world().player()).position.z > z + 0.1f);
    CHECK(engine->scene().transform(game.world().player()).position.x == doctest::Approx(9.0f - World::playerRadius).epsilon(0.002));
}

TEST_CASE("the move direction from the keys is normalized and opposite keys cancel")
{
    auto engine = makeEngine();
    const Controls controls = defineControls(engine->actions());
    Lens::InputSink& sink = engine->inputSink();
    const auto direction = [&] {
        runFrames(*engine, 1); // the actions are worked out at the start of a frame
        return readMoveDirection(engine->actions(), controls.moveX, controls.moveY);
    };
    CHECK(Lens::length(direction()) == 0.0f);

    sink.keyEvent(Lens::Key::W, true);
    sink.keyEvent(Lens::Key::D, true);
    const Lens::Vec2 diagonal = direction();
    CHECK(Lens::length(diagonal) == doctest::Approx(1.0f)); // not faster on the diagonal
    CHECK(diagonal.y < 0.0f);                               // W is away from the camera (-Z)
    CHECK(diagonal.x > 0.0f);

    sink.keyEvent(Lens::Key::S, true); // W and S together
    sink.keyEvent(Lens::Key::W, true);
    sink.keyEvent(Lens::Key::D, false);
    CHECK(Lens::length(direction()) == 0.0f);
}

TEST_CASE("the player can also be moved with the left stick and the d-pad, and a little stick drift does nothing")
{
    auto engine = makeEngine();
    const Controls controls = defineControls(engine->actions());
    Lens::InputSink& sink = engine->inputSink();
    const auto direction = [&] {
        runFrames(*engine, 1);
        return readMoveDirection(engine->actions(), controls.moveX, controls.moveY);
    };

    sink.gamepadAxisEvent(0, Lens::GamepadAxis::LeftX, 0.05f); // a stick that does not rest at the middle
    CHECK(Lens::length(direction()) == 0.0f);

    sink.gamepadAxisEvent(0, Lens::GamepadAxis::LeftX, 1.0f);
    sink.gamepadAxisEvent(0, Lens::GamepadAxis::LeftY, -1.0f); // up on the stick is away from you
    const Lens::Vec2 pushed = direction();
    CHECK(pushed.x > 0.0f);
    CHECK(pushed.y < 0.0f);
    CHECK(Lens::length(pushed) == doctest::Approx(1.0f));

    sink.gamepadAxisEvent(0, Lens::GamepadAxis::LeftX, 0.0f);
    sink.gamepadAxisEvent(0, Lens::GamepadAxis::LeftY, 0.0f);
    sink.gamepadButtonEvent(0, Lens::GamepadButton::DpadLeft, true);
    CHECK(direction().x < 0.0f);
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

TEST_CASE("the parts of a model hang under its root, follow it, and go with it")
{
    auto engine = makeEngine();
    Lens::Scene& scene = engine->scene();
    RoundConfig config;
    const Round game(*engine, config);
    const Lens::EntityId root = game.world().player();
    const std::vector<Lens::EntityId> parts = scene.children(root);
    if (parts.empty()) return; // without the model files the player is a single cube

    const Lens::Vec3 before = scene.worldMatrix(parts.front())[3].xyz();
    scene.transform(root).position += Lens::Vec3{2.0f, 0.0f, 0.0f};
    CHECK(scene.worldMatrix(parts.front())[3].x == doctest::Approx(before.x + 2.0f));

    scene.destroy(root);
    CHECK_FALSE(scene.exists(parts.front()));
}

TEST_CASE("a crate knocks once for a burst of bumps, and not at all without a sound")
{
    auto engine = makeEngine();
    Lens::Scene& scene = engine->scene();
    const std::vector<float> samples(4800, 0.2f);
    const Lens::SoundHandle sound = engine->assets().createSound(1, 48000, samples.data(), samples.size());
    const Lens::EntityId crate = scene.create("Crate");
    scene.transform(crate).position = {1, 0, 2};
    auto& knock = scene.attach<CrateSound>(crate, engine->audio(), sound);

    knock.onCollisionEnter(Lens::NullEntityId);
    CHECK(engine->audio().playingCount() == 1);
    knock.onCollisionEnter(Lens::NullEntityId); // the same instant: the same knock
    CHECK(engine->audio().playingCount() == 1);

    const Lens::EntityId quiet = scene.create("Quiet");
    auto& silent = scene.attach<CrateSound>(quiet, engine->audio(), Lens::SoundHandle{});
    silent.onCollisionEnter(Lens::NullEntityId);
    CHECK(engine->audio().playingCount() == 1);
}

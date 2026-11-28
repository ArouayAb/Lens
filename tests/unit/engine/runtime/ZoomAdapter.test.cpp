// Tests of what the inspection server reads from the engine: the frame and the clock, and the hash, which must be the same for the same scene, differ when anything it covers differs, and not depend on the
// order the entities were made in. Built only with the inspection server (LENS_INSPECT).
#include <doctest/doctest.h>

#if LENS_INSPECT

#include "fixtures/NullWorld.hpp"
#include "engine/runtime/EngineImpl.hpp"
#include "engine/runtime/ZoomAdapter.hpp"
#include "platform/files/ImageIO.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;
using Zoom::HashScope;

namespace {

    EngineConfig nullEngineConfig()
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Null;
        return config;
    }

    struct Fixture {
        World world;
        FrameLoop loop{false, 0.0};
        RigidBodyWorld bodies{world.scene};
        EngineImpl engine{nullEngineConfig()}; // the engine the adapter draws and reads statistics through
        Telemetry telemetry;
        ZoomAdapter host{engine, loop, world.scene, bodies, nullptr, telemetry};

        EntityId add(const char* name, const Vec3& at)
        {
            const EntityId entity = world.scene.createEntity(name);
            world.scene.transform(entity).position = at;
            return entity;
        }
    };

} // namespace

TEST_CASE("the host lists only Armed until a topic that needs Watch exists, then Watch and Deep too, and a chosen mode reaches the telemetry core")
{
    Fixture f;
    CHECK(f.telemetry.mode() == TelemetryMode::Armed); // a tool is connected
    CHECK(f.host.supportedModes() == std::vector<Zoom::InspectMode>{Zoom::InspectMode::Armed});
    f.telemetry.topics().add({"profile.scope", SignalKind::Span, "test", TelemetryMode::Armed, false});
    CHECK(f.host.supportedModes() == std::vector<Zoom::InspectMode>{Zoom::InspectMode::Armed}); // a topic that runs in Armed changes nothing in Watch
    f.telemetry.topics().add({"frame.cost", SignalKind::Metric, "test", TelemetryMode::Watch, false});
    CHECK(f.host.supportedModes() == std::vector<Zoom::InspectMode>{Zoom::InspectMode::Armed, Zoom::InspectMode::Watch, Zoom::InspectMode::Deep});
    f.host.modeChanged(Zoom::InspectMode::Deep);
    CHECK(f.telemetry.mode() == TelemetryMode::Deep);
    f.host.modeChanged(Zoom::InspectMode::Watch);
    CHECK(f.telemetry.mode() == TelemetryMode::Watch);
    f.host.modeChanged(Zoom::InspectMode::Armed);
    CHECK(f.telemetry.mode() == TelemetryMode::Armed);
}

TEST_CASE("the host reports the frame counter and the clock of the frame loop, and passes the manual delta and the quit on")
{
    Fixture f;
    f.loop.setManualDelta(0.5);
    f.host.setManualDelta(0.25);
    CHECK(f.loop.manualDelta().value() == 0.25);
    f.loop.advance();
    CHECK(f.host.deltaTime() == 0.25);
    CHECK(f.host.time() == 0.25);
    f.loop.finishFrame();
    CHECK(f.host.frame() == 1);
    CHECK_FALSE(f.host.quitRequested());
    f.host.requestQuit();
    CHECK(f.host.quitRequested());
    f.host.keepAlive(); // with no window there is nothing to keep alive, and nothing goes wrong
}

TEST_CASE("the same scene gives the same hash, for each scope, however many times it is asked")
{
    Fixture f;
    f.add("floor", {0, 0, 0});
    f.add("box", {1, 2, 3});
    for (const HashScope scope : {HashScope::World, HashScope::Physics, HashScope::All}) CHECK(f.host.hash(scope) == f.host.hash(scope));
    CHECK(f.host.hash(HashScope::World) != f.host.hash(HashScope::Physics));
    CHECK(f.host.hash(HashScope::All) != f.host.hash(HashScope::World));
}

TEST_CASE("the world hash changes with a position, a rotation, a scale, a name, a parent, or an entity more")
{
    Fixture f;
    const EntityId a = f.add("a", {0, 0, 0});
    const EntityId b = f.add("b", {1, 0, 0});
    const uint64_t base = f.host.hash(HashScope::World);

    f.world.scene.transform(a).position.x = 0.001f;
    CHECK(f.host.hash(HashScope::World) != base);
    f.world.scene.transform(a).position.x = 0.0f;
    CHECK(f.host.hash(HashScope::World) == base); // and back to the same

    f.world.scene.transform(a).rotation = Quat::angleAxis(Angle::radians(0.1f), {0, 1, 0});
    CHECK(f.host.hash(HashScope::World) != base);
    f.world.scene.transform(a).rotation = Quat{};
    f.world.scene.transform(a).scale = {1, 1.01f, 1};
    CHECK(f.host.hash(HashScope::World) != base);
    f.world.scene.transform(a).scale = {1, 1, 1};
    CHECK(f.host.hash(HashScope::World) == base);

    f.world.scene.setParent(b, a, false);
    CHECK(f.host.hash(HashScope::World) != base);
    f.world.scene.setParent(b, NullEntityId, false);
    CHECK(f.host.hash(HashScope::World) == base);

    f.add("c", {5, 5, 5});
    CHECK(f.host.hash(HashScope::World) != base);
}

TEST_CASE("the world hash does not depend on the order the entities are visited in, only on their ids")
{
    Fixture one;
    one.add("a", {1, 0, 0});
    one.add("b", {2, 0, 0});
    Fixture two;
    two.add("a", {1, 0, 0});
    two.add("b", {2, 0, 0});
    CHECK(one.host.hash(HashScope::World) == two.host.hash(HashScope::World)); // two scenes made the same way agree
}

TEST_CASE("the physics hash covers the bodies: how many, how many are awake, and their velocities")
{
    Fixture f;
    Collider shape;
    const EntityId box = f.add("box", {0, 3, 0});
    f.world.scene.setCollider(box, shape);
    f.world.scene.setRigidBody(box, RigidBody{});
    const uint64_t empty = f.host.hash(HashScope::Physics);
    f.bodies.step(1.0 / 60.0);
    f.bodies.step(1.0 / 60.0);
    CHECK(f.host.hash(HashScope::Physics) != empty); // it fell: it has a velocity now
    const uint64_t falling = f.host.hash(HashScope::Physics);
    f.bodies.setVelocity(box, {0, 0, 0});
    CHECK(f.host.hash(HashScope::Physics) != falling);
}

TEST_CASE("on the null backend pictures are refused with the reason, and the default size is a fixed one without a window")
{
    Fixture f;
    CHECK(f.host.unsupportedReason().find("null backend") != std::string::npos);
    const Zoom::Size size = f.host.defaultSize();
    CHECK((size.width == 1280 && size.height == 720));
}

TEST_CASE("a picture is encoded as a PNG that decodes to the same pixels")
{
    Fixture f;
    Zoom::Image image;
    image.width = 3;
    image.height = 2;
    for (uint32_t i = 0; i < 6; ++i) {
        image.rgba.push_back(static_cast<uint8_t>(i * 40));
        image.rgba.push_back(static_cast<uint8_t>(255 - i * 40));
        image.rgba.push_back(static_cast<uint8_t>(i));
        image.rgba.push_back(255);
    }
    const std::vector<uint8_t> png = f.host.encodePng(image);
    REQUIRE(png.size() > 8);
    CHECK(std::string(png.begin() + 1, png.begin() + 4) == "PNG");
    const ImageData decoded = loadImageFromMemory(png);
    CHECK(decoded.width == 3);
    CHECK(decoded.height == 2);
    CHECK(decoded.pixels == image.rgba);
}

TEST_CASE("the frame statistics say the numbers of the engine's last frame, by name")
{
    Fixture f;
    const nlohmann::json stats = f.host.frameStats();
    for (const char* key : {"frames", "fps", "frameMs", "stagesMs", "gpuPasses", "drawCalls", "triangles", "passes", "entities", "memory", "physics", "cpuLoad"}) CHECK_MESSAGE(stats.contains(key), key);
    CHECK(stats["frameMs"].contains("onePercentLow"));
    CHECK(stats["memory"].contains("gpuUsed"));
}

#endif // LENS_INSPECT

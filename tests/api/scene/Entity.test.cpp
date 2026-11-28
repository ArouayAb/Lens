// Tests of the public API: Entity, the base class of game objects, and how the engine finds and runs them. Written as a user of Lens would
// write them: public headers and the shared library only.
#include <doctest/doctest.h>

#include <filesystem>
#include <lens/lens.hpp>
#include <string>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    // Types made known with nothing but LENS_ENTITY: no call, no engine. The registration happens while this test program starts, through the
    // shared library, exactly as it would in a game.
    class Marker final : public Entity {
    public:
        explicit Marker(const Properties& properties) : value_(properties.number("value", -1.0)), label_(properties.text("label", "none")) {}
        void onUpdate() override { transform().position.x = static_cast<float>(value_); }
        [[nodiscard]] double value() const { return value_; }
        [[nodiscard]] const std::string& label() const { return label_; }

    private:
        double value_;
        std::string label_;
    };
    LENS_ENTITY(Marker);

    class Wanderer final : public Entity { // a type with no settings: made with its default constructor
    public:
        void onUpdate() override { transform().position.z += static_cast<float>(deltaTime()); }
    };
    LENS_ENTITY(Wanderer);

} // namespace

TEST_CASE("an entity starts once and updates every frame")
{
    auto engine = makeNullEngine();
    int starts = 0;
    int updates = 0;
    const EntityId entity = engine->scene().createEntity("Thing");
    engine->scene().attach<Counter>(entity, &starts, &updates);

    for (int i = 0; i < 3; ++i) {
        REQUIRE(engine->beginFrame());
        engine->endFrame();
    }
    CHECK(starts == 1);
    CHECK(updates == 3);
    CHECK(engine->frameCount() == 3);

    // An entity made later starts on its own first frame.
    engine->scene().spawn<Counter>("Second", &starts, &updates);
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    CHECK(starts == 2);
    CHECK(updates == 5);
}

TEST_CASE("objects are released when their entity or the engine goes away, and onDestroy runs for the entity that is removed")
{
    static int alive = 0;
    static int destroyHooks = 0;
    struct Tracked final : Entity {
        Tracked() { ++alive; }
        ~Tracked() override { --alive; }
        void onDestroy() override { ++destroyHooks; }
    };

    {
        auto engine = makeNullEngine();
        const EntityId a = engine->scene().createEntity("A");
        engine->scene().attach<Tracked>(a);
        engine->scene().spawn<Tracked>("B");
        CHECK(alive == 2);
        engine->scene().destroy(a);
        CHECK(alive == 1);
        CHECK(destroyHooks == 1);
    }
    CHECK(alive == 0);
    CHECK(destroyHooks == 1); // the engine going away is not a removal
}

TEST_CASE("an entity can create and remove entities, even its own, while it runs")
{
    class Spawner final : public Entity {
    public:
        void onUpdate() override
        {
            scene().createEntity("Child"); // creating while the engine iterates is fine
            destroy();                     // and so is removing yourself, once everything ran
        }
    };

    auto engine = makeNullEngine();
    const EntityId spawner = engine->scene().spawn<Spawner>("Spawner").id();

    REQUIRE(engine->beginFrame());
    CHECK_FALSE(engine->scene().exists(spawner));
    CHECK(engine->scene().find("Child") != NullEntityId);
    CHECK(engine->scene().entityCount() == 1);
}

TEST_CASE("what an entity can use: its transform, the scene, the time and the input")
{
    struct Probe final : Entity {
        double* dt;
        double* now;
        bool* space;
        std::string* myName;
        void onUpdate() override
        {
            *dt = deltaTime();
            *now = time();
            *space = input().isDown(Key::Space);
            *myName = name();
            transform().position.y = 5.0f;
        }
    };
    auto engine = makeNullEngine(); // the helper's engine runs at a fixed time
    double dt = -1.0, now = -1.0;
    bool space = false;
    std::string myName;
    Probe& probe = engine->scene().spawn<Probe>("Probe");
    probe.dt = &dt;
    probe.now = &now;
    probe.space = &space;
    probe.myName = &myName;

    engine->inputSink().keyEvent(Key::Space, true);
    REQUIRE(engine->beginFrame());
    CHECK(dt == engine->deltaTime());
    CHECK(now == engine->time());
    CHECK(space);
    CHECK(myName == "Probe");
    CHECK(engine->scene().transform(probe.id()).position.y == 5.0f);
}

TEST_CASE("LENS_ENTITY makes a type usable from scene files, with its settings, and from code by name")
{
    auto engine = makeNullEngine();
    const auto path = writeScene("lens_api_marker.json",
                                 R"({ "entities": [ { "name": "M", "type": "Marker", "value": 7, "label": "seven" }, { "name": "W", "type": "Wanderer" } ] })");
    CHECK(engine->scene().loadFile(path.string().c_str()) == 2);
    std::filesystem::remove(path);

    const EntityId marker = engine->scene().find("M");
    CHECK(std::string(engine->scene().typeName(marker)) == "Marker");
    const Marker* object = engine->scene().get<Marker>(marker);
    REQUIRE(object != nullptr);
    CHECK(object->value() == 7.0);
    CHECK(object->label() == "seven");
    CHECK(engine->scene().get<Wanderer>(marker) == nullptr); // an entity's object is only found as its own type

    REQUIRE(engine->beginFrame());
    CHECK(engine->scene().transform(marker).position.x == doctest::Approx(7.0f));

    const EntityId byName = engine->scene().spawnType("Marker", "Made by name"); // default settings
    REQUIRE(byName != NullEntityId);
    CHECK(engine->scene().get<Marker>(byName)->value() == -1.0);
    CHECK(engine->scene().get<Marker>(byName)->label() == "none");
}

TEST_CASE("an entity type can also be registered on one engine only, by name or by type")
{
    struct Local final : Entity {
        void onUpdate() override { transform().position.x = 3.0f; }
    };

    auto engine = makeNullEngine();
    REQUIRE(engine->registerEntity<Local>("Local"));
    const EntityId entity = engine->scene().spawnType("Local", "L");
    REQUIRE(entity != NullEntityId);
    REQUIRE(engine->beginFrame());
    CHECK(engine->scene().transform(entity).position.x == 3.0f);

    auto other = makeNullEngine(); // another engine does not know it
    CHECK(other->scene().spawnType("Local") == NullEntityId);
    CHECK(std::string(lastError()).find("Unknown entity type 'Local'") != std::string::npos);
}

TEST_CASE("registering a type needs a name and a factory")
{
    CHECK_FALSE(registerEntityType(nullptr, &detail::makeEntity<Wanderer>, nullptr));
    CHECK_FALSE(registerEntityType("", &detail::makeEntity<Wanderer>, nullptr));
    CHECK_FALSE(registerEntityType("NoFactory", nullptr, nullptr));
    CHECK_FALSE(std::string(lastError()).empty());
    CHECK(registerEntityType("WandererAgain", &detail::makeEntity<Wanderer>, nullptr));
}

TEST_CASE("the types that come with the engine are known by name")
{
    auto engine = makeNullEngine();
    for (const char* builtin : {"Spin", "Orbit", "FlyCamera"}) {
        const EntityId entity = engine->scene().spawnType(builtin, builtin);
        CHECK(entity != NullEntityId);
        CHECK(std::string(engine->scene().typeName(entity)) == builtin);
    }
}

TEST_CASE("the old way of attaching scripts to a scene file entity is refused with a hint")
{
    auto engine = makeNullEngine();
    const auto path = writeScene("lens_api_old_scripts.json", R"({ "entities": [ { "name": "A", "scripts": [ { "type": "Spin" } ] } ] })");
    CHECK(engine->scene().loadFile(path.string().c_str()) < 0);
    CHECK(std::string(lastError()).find("\"type\"") != std::string::npos);
    std::filesystem::remove(path);
}

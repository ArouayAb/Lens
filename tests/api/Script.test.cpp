// Tests of the public API: Script. Written as a user of Lens would write them: public headers and the shared library only.
#include <doctest/doctest.h>

#include <filesystem>
#include <lens/lens.hpp>
#include "ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

TEST_CASE("a script starts once and updates every frame")
{
    auto engine = makeNullEngine();
    int starts = 0;
    int updates = 0;
    const Entity entity = engine->scene().createEntity("Thing");
    engine->scene().addScript<Counter>(entity, &starts, &updates);

    for (int i = 0; i < 3; ++i) {
        REQUIRE(engine->beginFrame());
        engine->endFrame();
    }
    CHECK(starts == 1);
    CHECK(updates == 3);
    CHECK(engine->frameCount() == 3);

    // A script attached later starts on its own first frame.
    engine->scene().addScript<Counter>(entity, &starts, &updates);
    REQUIRE(engine->beginFrame());
    engine->endFrame();
    CHECK(starts == 2);
    CHECK(updates == 5);
}

TEST_CASE("scripts are destroyed when their entity or the engine goes away")
{
    static int alive = 0;
    struct Tracked final : Script {
        Tracked() { ++alive; }
        ~Tracked() override { --alive; }
    };

    {
        auto engine = makeNullEngine();
        const Entity a = engine->scene().createEntity("A");
        engine->scene().addScript<Tracked>(a);
        engine->scene().addScript<Tracked>(engine->scene().createEntity("B"));
        CHECK(alive == 2);
        engine->scene().destroy(a);
        CHECK(alive == 1);
    }
    CHECK(alive == 0);
}

TEST_CASE("scripts can create and remove entities, even their own, while they run")
{
    class Spawner final : public Script {
    public:
        void onUpdate(ScriptContext& context) override
        {
            context.scene.createEntity("Child");      // creating while the system iterates is fine
            context.scene.destroyLater(context.self); // and so is removing yourself, once everything ran
        }
    };

    auto engine = makeNullEngine();
    const Entity spawner = engine->scene().createEntity("Spawner");
    engine->scene().addScript<Spawner>(spawner);

    REQUIRE(engine->beginFrame());
    CHECK_FALSE(engine->scene().exists(spawner));
    CHECK(engine->scene().find("Child") != NullEntity);
    CHECK(engine->scene().entityCount() == 1);
}

TEST_CASE("a script can be registered by name and then used from code and from scene files")
{
    struct Marker final : Script {
        explicit Marker(const ScriptParams& params) : value(params.number("value", -1.0)) {}
        void onUpdate(ScriptContext& context) override { context.transform().position.x = static_cast<float>(value); }
        double value;
    };

    auto engine = makeNullEngine();
    REQUIRE(engine->registerScript<Marker>("Marker"));

    const auto path = writeScene("lens_api_marker.json", R"({ "entities": [ { "name": "M", "scripts": [ { "type": "Marker", "value": 7 } ] } ] })");
    CHECK(engine->scene().loadFile(path.string().c_str()) == 1);
    std::filesystem::remove(path);

    REQUIRE(engine->beginFrame());
    CHECK(engine->scene().transform(engine->scene().find("M")).position.x == doctest::Approx(7.0f));
}

// Tests of the public API: Profiler, the scoped timers. Written as a user of Lens would write them: public headers and the shared library only.
#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <string>
#include <thread>
#include <lens/lens.hpp>
#include "ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    Ptr<Engine> makeProfiledEngine(bool profiler = true)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Null;
        config.settings.developer.profiler = profiler;
        return Engine::create(config);
    }

    void runFrame(Engine& engine)
    {
        REQUIRE(engine.beginFrame());
        engine.endFrame();
    }

    const ProfileScopeRecord* find(const Profiler& profiler, const char* name)
    {
        for (size_t i = 0; i < profiler.scopeCount(); ++i) {
            if (std::string(profiler.scopes()[i].name) == name) return &profiler.scopes()[i];
        }
        return nullptr;
    }

    // An entity that times a part of its own code.
    class Timed final : public Entity {
    public:
        void onUpdate() override
        {
            LENS_PROFILE(profiler(), "Timed: onUpdate");
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        }
    };

} // namespace

TEST_CASE("the profiler is off unless the developer setting asks for it, and then it records nothing")
{
    auto engine = makeProfiledEngine(false);
    CHECK_FALSE(engine->profiler().enabled());
    runFrame(*engine);
    runFrame(*engine);
    CHECK(engine->profiler().scopeCount() == 0);
}

TEST_CASE("the engine times its own parts, and they nest inside the frame")
{
    auto engine = makeProfiledEngine();
    runFrame(*engine);
    const Profiler& profiler = engine->profiler();
    CHECK(profiler.enabled());

    CHECK(find(profiler, "Events") != nullptr);
    CHECK(find(profiler, "Actions") != nullptr);
    CHECK(find(profiler, "Update") != nullptr);
    CHECK(find(profiler, "Physics events") != nullptr);
    CHECK(find(profiler, "Audio") != nullptr);
    CHECK(find(profiler, "Render") != nullptr);
    CHECK(find(profiler, "Statistics") != nullptr);

    // The scopes are in the order the frame ran them, and begin when the previous one ended or later.
    CHECK(find(profiler, "Events")->startMs <= find(profiler, "Update")->startMs);
    CHECK(find(profiler, "Update")->startMs <= find(profiler, "Render")->startMs);
    CHECK(profiler.droppedScopes() == 0);
}

TEST_CASE("the physics steps of a frame are timed one by one, and only when the frame owes one")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    config.settings.developer.profiler = true;
    config.settings.physics.stepsPerSecond = 100; // a step is 10 ms
    auto engine = Engine::create(config);

    runFrame(*engine); // the first frame has no time behind it
    CHECK(find(engine->profiler(), "Physics step") == nullptr);

    std::this_thread::sleep_for(std::chrono::milliseconds(35));
    runFrame(*engine);
    const Profiler& profiler = engine->profiler();
    const auto steps = std::count_if(profiler.scopes(), profiler.scopes() + profiler.scopeCount(), [](const ProfileScopeRecord& scope) { return std::string(scope.name) == "Physics step"; });
    CHECK(steps >= 3);
    CHECK(engine->stats().physics.steps == static_cast<uint32_t>(steps));
}

TEST_CASE("a game times its own code with LENS_PROFILE, from an entity and from outside one")
{
    auto engine = makeProfiledEngine();
    engine->scene().spawn<Timed>("Timed");
    runFrame(*engine); // onStart
    runFrame(*engine); // onUpdate again

    const Profiler& profiler = engine->profiler();
    const ProfileScopeRecord* inside = find(profiler, "Timed: onUpdate");
    REQUIRE(inside != nullptr);
    CHECK(inside->durationMs >= 2.5);
    const ProfileScopeRecord* update = find(profiler, "Update");
    REQUIRE(update != nullptr);
    CHECK(inside->depth == update->depth + 1); // inside the engine's own scope

    REQUIRE(engine->beginFrame());
    {
        LENS_PROFILE(engine->profiler(), "My own code");
    }
    engine->endFrame();
    CHECK(find(profiler, "My own code") != nullptr);
}

TEST_CASE("the profiler can be switched on while the game runs, from the next frame")
{
    auto engine = makeProfiledEngine(false);
    runFrame(*engine);
    CHECK(engine->profiler().scopeCount() == 0);

    EngineSettings settings = engine->settings();
    settings.developer.profiler = true;
    engine->applySettings(settings);
    runFrame(*engine);
    CHECK(engine->profiler().scopeCount() > 0);

    settings.developer.profiler = false;
    engine->applySettings(settings);
    runFrame(*engine);
    CHECK(engine->profiler().scopeCount() == 0);
}

TEST_CASE("the history holds the last frames, and a frame that was slow is found with its scopes")
{
    EngineConfig config;
    config.headless = true;
    config.device.backend = Backend::Null;
    config.settings.developer.profiler = true;
    config.settings.developer.historyFrames = 60;
    config.settings.developer.hitchMs = 50.0f; // far above what an empty frame takes, even on a busy machine
    auto engine = Engine::create(config);

    for (int frame = 0; frame < 90; ++frame) {
        REQUIRE(engine->beginFrame());
        if (frame == 40) {
            LENS_PROFILE(engine->profiler(), "The slow part");
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
        }
        engine->endFrame();
    }

    const Profiler& profiler = engine->profiler();
    REQUIRE(profiler.historyCount() == 60);
    CHECK(profiler.historyAt(59).frame == 90);
    CHECK(profiler.historyAt(0).frame == 31);
    CHECK(profiler.historyAt(59).frameMs < 50.0);

    REQUIRE(profiler.hitchCount() == 1);
    const HitchCapture& hitch = profiler.hitchAt(0);
    CHECK(hitch.frame == 41);
    CHECK(hitch.frameMs >= 79.0);
    CHECK(hitch.thresholdMs == 50.0);
    CHECK(hitch.frameCount == 11); // five frames before, the slow one and five after
    const CapturedFrame& slowFrame = hitch.frames[hitch.hitchIndex];
    CHECK(slowFrame.sample.hitch);
    bool found = false;
    for (uint32_t i = 0; i < slowFrame.sample.scopeCount; ++i) {
        if (std::string(slowFrame.scopes[i].name) == "The slow part") {
            found = true;
            CHECK(slowFrame.scopes[i].durationMs >= 79.0);
        }
    }
    CHECK(found); // the capture says what the slow frame did
}

TEST_CASE("a game that never hitches has no hitches, and the history needs the profiler to be on")
{
    auto off = makeProfiledEngine(false);
    for (int i = 0; i < 5; ++i) runFrame(*off);
    CHECK(off->profiler().historyCount() == 0);

    auto on = makeProfiledEngine();
    for (int i = 0; i < 50; ++i) runFrame(*on);
    CHECK(on->profiler().historyCount() == 50);
    CHECK(on->profiler().hitchCount() == 0);
}

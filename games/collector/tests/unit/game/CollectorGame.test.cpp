// Tests of Collector's CollectorGame: the Lens::Game the engine runs.
#include <doctest/doctest.h>

#include <filesystem>
#include <string>
#include <vector>
#include "game/CollectorGame.hpp"

#include "CollectorSupport.hpp"

using namespace Collector;
using namespace CollectorTest;

namespace {

    // Offers `arguments` to the game the way the engine does, and returns how many it took.
    size_t offer(CollectorGame& game, const std::vector<std::string>& arguments)
    {
        std::vector<const char*> words;
        for (const std::string& argument : arguments) words.push_back(argument.c_str());
        return game.onOption(words.data(), words.size());
    }

    Lens::GameInfo infoFor(const std::string& directory)
    {
        return Lens::GameInfo{"Collector", directory.c_str()};
    }

} // namespace

TEST_CASE("the game takes its own options, with their values, and refuses what is not its own")
{
    CollectorGame game;
    CHECK(offer(game, {"--seed", "5"}) == 2);
    CHECK(offer(game, {"--assets", "some/folder"}) == 2);
    CHECK(offer(game, {"--assets", ""}) == 2); // an empty folder is an answer: a plain floor
    CHECK(offer(game, {"--selftest"}) == 1);
    CHECK(offer(game, {"--unknown"}) == 0);
    CHECK(offer(game, {"--seed"}) == 0);          // no value
    CHECK(offer(game, {"--seed", "many"}) == 0);  // not a number
    CHECK(offer(game, {"--assets"}) == 0);
    CHECK(std::string(game.usage()).find("--seed") != std::string::npos);
    CHECK(std::string(game.usage()).find("--selftest") != std::string::npos);
}

TEST_CASE("a normal run leaves the engine's configuration alone, a self-test gives itself a settings file and turns the developer tools on")
{
    Lens::EngineConfig config;
    config.settingsFile = "/the/players/file.json";
    {
        CollectorGame game;
        game.onConfigure(config);
        CHECK(std::string(config.settingsFile) == "/the/players/file.json");
        CHECK_FALSE(config.settings.developer.enabled);
    }
    {
        CollectorGame game;
        REQUIRE(offer(game, {"--selftest"}) == 1);
        game.onConfigure(config);
        CHECK(std::string(config.settingsFile) != "/the/players/file.json"); // never the player's
        CHECK(std::string(config.settingsFile).find(std::filesystem::temp_directory_path().string()) == 0); // in the temporary folder
        CHECK_FALSE(std::filesystem::exists(config.settingsFile)); // empty at the start
        CHECK(config.settings.developer.enabled);
    }
    Lens::EngineConfig headlessConfig; // no settings file (a headless run): none is made up
    CollectorGame game;
    REQUIRE(offer(game, {"--selftest"}) == 1);
    game.onConfigure(headlessConfig);
    CHECK(headlessConfig.settingsFile == nullptr);
    CHECK(headlessConfig.settings.developer.enabled);
}

TEST_CASE("when the engine is ready the game builds the world, and moves it every frame")
{
    auto engine = makeEngine();
    CollectorGame game;
    REQUIRE(offer(game, {"--assets", ""}) == 2);
    const std::string directory = "/not/used";
    game.onStart(*engine, infoFor(directory));
    CHECK(engine->scene().find("Player") != Lens::NullEntityId);

    const Lens::Vec3 hazardBefore = engine->scene().transform(engine->scene().find("Player")).position;
    for (int i = 0; i < 3; ++i) {
        REQUIRE(engine->beginFrame());
        game.onUpdate(engine->deltaTime());
        engine->endFrame();
    }
    CHECK(engine->scene().transform(engine->scene().find("Player")).position.y == doctest::Approx(hazardBefore.y));
    game.onShutdown();
}

TEST_CASE("a self-test presses keys by itself and asks the engine to quit when it is done")
{
    auto engine = makeEngine();
    CollectorGame game;
    REQUIRE(offer(game, {"--selftest"}) == 1);
    REQUIRE(offer(game, {"--assets", ""}) == 2);
    game.onStart(*engine, infoFor(""));

    int frames = 0;
    while (frames < 1000 && engine->beginFrame()) {
        game.onUpdate(0.016);
        engine->endFrame();
        ++frames;
    }
    CHECK(frames > 300);
    CHECK(frames < 1000); // it quit by itself
    CHECK_FALSE(engine->beginFrame());
}

TEST_CASE("the engine can run the game as a program: options, project folder and all")
{
    REQUIRE(Lens::registerGameType("CollectorGame", [] () -> Lens::Game* { return new CollectorGame; }));
    std::vector<std::string> arguments{"collector", "--headless", "--backend", "null", "--frames", "5", "--seed", "3", "--assets", ""};
    std::vector<char*> argv;
    for (std::string& argument : arguments) argv.push_back(argument.data());
    CHECK(Lens::runApplication(static_cast<int>(argv.size()), argv.data()) == 0);

    std::vector<std::string> wrong{"collector", "--headless", "--backend", "null", "--seed", "x"};
    std::vector<char*> wrongArgv;
    for (std::string& argument : wrong) wrongArgv.push_back(argument.data());
    CHECK(Lens::runApplication(static_cast<int>(wrongArgv.size()), wrongArgv.data()) == 2);
}

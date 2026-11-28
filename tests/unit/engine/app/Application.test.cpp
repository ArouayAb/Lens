// Tests of Application: a whole game run from its command line and project file, headless on the null backend.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <lens/lens.hpp>
#include <sstream>
#include <string>
#include <vector>
#include "engine/app/Application.hpp"
#include "engine/app/GameRegistry.hpp"
#include "data/TestResources.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;
namespace fs = std::filesystem;

namespace {

    struct Run {
        int code{-1};
        std::string out;
        std::string err;
    };

    Run run(const std::vector<std::string>& arguments)
    {
        std::ostringstream out;
        std::ostringstream err;
        Run result;
        result.code = runGame(arguments, "/somewhere/game", out, err);
        result.out = out.str();
        result.err = err.str();
        return result;
    }

    // A project in a folder of its own: lens.json with this content, and a startup scene with these entities.
    struct Project {
        fs::path folder = fs::temp_directory_path() / uniqueName("lens_game");
        Project(const std::string& entities, const std::string& extraKeys = "")
        {
            fs::create_directories(folder);
            std::ofstream(folder / "lens.json") << R"({ "title": "Test game", "startupScene": "main.json")" << extraKeys << " }";
            std::ofstream(folder / "main.json") << R"({ "entities": [ )" << entities << " ] }";
        }
        ~Project() { fs::remove_all(folder); }
        [[nodiscard]] std::string file() const { return (folder / "lens.json").string(); }
    };

    // Counts the frames in which an entity of this type ran; the count lives in the test.
    int frames = 0;
    struct Ticker final : Entity {
        void onUpdate() override { ++frames; }
    };

    Entity* makeTicker(const Properties&, void*)
    {
        return new Ticker;
    }

    const std::vector<std::string> headlessNull{"--headless", "--backend", "null"};

    std::vector<std::string> with(std::vector<std::string> arguments, const std::vector<std::string>& more)
    {
        arguments.insert(arguments.end(), more.begin(), more.end());
        return arguments;
    }

} // namespace

TEST_CASE("--help prints the options of the engine and succeeds")
{
    const Run result = run({"--help"});
    CHECK(result.code == 0);
    CHECK(result.out.find("--headless") != std::string::npos);
    CHECK(result.err.empty());
}

TEST_CASE("a wrong option value is reported with the usage, and is a usage error")
{
    const Run result = run({"--frames", "many"});
    CHECK(result.code == 2);
    CHECK(result.err.find("--frames needs a whole number") != std::string::npos);
    CHECK(result.err.find("--headless") != std::string::npos); // the usage follows
}

TEST_CASE("an option nobody knows is a usage error that names it")
{
    const Run result = run(with(headlessNull, {"--no-such-option"}));
    CHECK(result.code == 2);
    CHECK(result.err.find("Unknown option --no-such-option") != std::string::npos);
}

TEST_CASE("a game runs the entities of its startup scene for the frames asked for, and then succeeds")
{
    REQUIRE(registerEntityType("ApplicationTicker", &makeTicker, nullptr));
    const Project project(R"({ "name": "T", "type": "ApplicationTicker" })");
    frames = 0;
    const Run result = run(with(headlessNull, {"--project", project.file(), "--frames", "5"}));
    CHECK(result.err.empty());
    CHECK(result.code == 0);
    CHECK(frames == 5);
}

TEST_CASE("a game without a project file still runs, with nothing in it")
{
    const fs::path empty = fs::temp_directory_path() / uniqueName("lens_no_game");
    fs::create_directories(empty);
    std::ostringstream out;
    std::ostringstream err;
    const int code = runGame(with(headlessNull, {"--frames", "2"}), empty / "game", out, err);
    if (!fs::exists(fs::current_path() / "lens.json")) {
        CHECK(code == 0);
        CHECK(err.str().empty());
    }
    fs::remove_all(empty);
}

TEST_CASE("a project file that is not there, or is wrong, fails with a message that names it")
{
    const Run missing = run(with(headlessNull, {"--project", "/definitely/not/here/lens.json"}));
    CHECK(missing.code == 1);
    CHECK(missing.err.find("/definitely/not/here/lens.json") != std::string::npos);

    const Project wrong("", R"(, "tilte": "x")");
    const Run typo = run(with(headlessNull, {"--project", wrong.file()}));
    CHECK(typo.code == 1);
    CHECK(typo.err.find("unknown key 'tilte'") != std::string::npos);
}

TEST_CASE("a startup scene with a problem fails with the scene's message")
{
    const Project project(R"({ "name": "T", "type": "NoSuchEntityType" })");
    const Run result = run(with(headlessNull, {"--project", project.file(), "--frames", "1"}));
    CHECK(result.code == 1);
    CHECK(result.err.find("Unknown entity type 'NoSuchEntityType'") != std::string::npos);
}

TEST_CASE("the player's settings file is read when it exists, and a damaged one does not stop the game")
{
    const Project project("");
    const fs::path settings = project.folder / "player.json";

    std::ofstream(settings) << R"({ "graphics": { "msaa": 4 } })";
    const Run good = run(with(headlessNull, {"--project", project.file(), "--frames", "1", "--settings", settings.string()}));
    CHECK(good.code == 0);
    CHECK(good.out.find("Loaded settings from " + settings.string()) != std::string::npos);

    std::ofstream(settings) << "this is not json";
    const Run damaged = run(with(headlessNull, {"--project", project.file(), "--frames", "1", "--settings", settings.string()}));
    CHECK(damaged.code == 0);
}

TEST_CASE("a screenshot is written when the game is done")
{
    const Project project("");
    const fs::path picture = fs::temp_directory_path() / uniqueName("lens_game_shot.png");
    const Run result = run(with(headlessNull, {"--project", project.file(), "--frames", "1", "--screenshot", picture.string()}));
    CHECK(result.code == 0);
    CHECK(fs::exists(picture));
    fs::remove(picture);
}

TEST_CASE("--devtools and --msaa are applied on top of the settings")
{
    // Nothing shows without a window, but the run must accept them and succeed (the settings are limited to what the machine supports).
    const Project project("");
    const Run result = run(with(headlessNull, {"--project", project.file(), "--frames", "1", "--devtools", "--msaa", "4"}));
    CHECK(result.code == 0);
    CHECK(result.err.empty());
}

namespace {

    // A game that writes down what the engine did with it, in order.
    std::vector<std::string> calls;

    class RecordingGame final : public Game {
    public:
        size_t onOption(const char* const* arguments, size_t count) override
        {
            const std::string option = arguments[0];
            if (option == "--seed" && count >= 2) {
                calls.push_back(std::string("option seed ") + arguments[1]);
                return 2;
            }
            if (option == "--flag") {
                calls.push_back("option flag");
                return 1;
            }
            return 0;
        }
        [[nodiscard]] const char* usage() const override { return "  --seed N   the level\n  --flag     a flag\n"; }
        void onConfigure(EngineConfig& config) override
        {
            calls.push_back("configure");
            config.settings.graphics.msaa = 2;
        }
        void onStart(Engine& engine, const GameInfo& info) override
        {
            calls.push_back(std::string("start ") + info.title + " msaa " + std::to_string(engine.settings().graphics.msaa) + " entities " +
                            std::to_string(engine.scene().entityCount()));
            engine_ = &engine;
        }
        void onUpdate(double) override { calls.push_back("update " + std::to_string(engine_->frameCount())); }
        void onShutdown() override { calls.push_back("shutdown frames " + std::to_string(engine_->frameCount())); }
        ~RecordingGame() override { calls.push_back("destroyed"); }

    private:
        Engine* engine_{nullptr};
    };

    Game* makeRecordingGame()
    {
        return new RecordingGame;
    }

    // Registers the recording game for the length of a test.
    struct WithGame {
        WithGame()
        {
            calls.clear();
            static_cast<void>(registerGameType("RecordingGame", &makeRecordingGame));
        }
        ~WithGame() { clearRegisteredGameType(); }
    };

} // namespace

TEST_CASE("a game's hooks run in order: options, configure, start, an update per frame, shutdown, and the game is released")
{
    const WithGame withGame;
    const Project project(R"({ "name": "Existing", "type": "ApplicationTicker" })");
    REQUIRE(registerEntityType("ApplicationTicker", &makeTicker, nullptr));
    const Run result = run(with(headlessNull, {"--seed", "7", "--project", project.file(), "--flag", "--frames", "3"}));
    CHECK(result.err.empty());
    CHECK(result.code == 0);
    const std::vector<std::string> expected{"option seed 7",
                                            "option flag",
                                            "configure",
                                            "start Test game msaa 2 entities 1", // the startup scene is loaded before the game starts
                                            "update 0",
                                            "update 1",
                                            "update 2",
                                            "shutdown frames 3",
                                            "destroyed"};
    CHECK(calls == expected);
}

TEST_CASE("an option the game does not know is a usage error, and --help shows the game's options")
{
    const WithGame withGame;
    const Run unknown = run(with(headlessNull, {"--nonsense"}));
    CHECK(unknown.code == 2);
    CHECK(unknown.err.find("Unknown option --nonsense") != std::string::npos);
    CHECK(unknown.err.find("--seed N") != std::string::npos); // the usage includes the game's options

    const Run help = run({"--help"});
    CHECK(help.code == 0);
    CHECK(help.out.find("Options of the game") != std::string::npos);
    CHECK(help.out.find("--flag") != std::string::npos);

    CHECK(std::find(calls.begin(), calls.end(), "destroyed") != calls.end()); // made, and released, even though nothing ran
}

TEST_CASE("a game that has no use for an option it was offered, or claims more than there is, is a usage error")
{
    const WithGame withGame;
    CHECK(run(with(headlessNull, {"--seed"})).code == 2); // --seed with no value: the game returns 0 for it
}

TEST_CASE("--profile-out records the run, stops after the frames asked for, and saves the three files")
{
    const Project project(R"({ "name": "T", "type": "ApplicationTicker" })");
    const fs::path folder = fs::temp_directory_path() / uniqueName("lens_game_profile");
    REQUIRE(registerEntityType("ApplicationTicker", &makeTicker, nullptr));
    frames = 0;
    const Run result = run(with(headlessNull, {"--project", project.file(), "--profile-out", folder.string(), "--profile-warmup", "3", "--profile-frames", "20"}));
    CHECK(result.err.empty());
    CHECK(result.code == 0);
    CHECK(frames == 23); // three frames of warm-up that are not kept, and twenty that are
    CHECK(result.out.find("Profile of 20 frames saved to") != std::string::npos);
    for (const char* name : {"frames.csv", "trace.json", "summary.json"}) CHECK(fs::exists(folder / name));

    std::ifstream summary(folder / "summary.json");
    const std::string text((std::istreambuf_iterator<char>(summary)), std::istreambuf_iterator<char>());
    CHECK(text.find("\"frames\": 20") != std::string::npos);
    CHECK(text.find("\"warmupFramesSkipped\": 3") != std::string::npos);
    CHECK(text.find("\"profiler\": true") != std::string::npos); // the profiler was turned on for the run
    fs::remove_all(folder);
}

TEST_CASE("--profile-out without --profile-frames records until the program ends")
{
    const Project project(R"({ "name": "T", "type": "ApplicationTicker" })");
    const fs::path folder = fs::temp_directory_path() / uniqueName("lens_game_profile_all");
    REQUIRE(registerEntityType("ApplicationTicker", &makeTicker, nullptr));
    const Run result = run(with(headlessNull, {"--project", project.file(), "--profile-out", folder.string(), "--frames", "7"}));
    CHECK(result.code == 0);
    CHECK(result.out.find("Profile of 7 frames saved to") != std::string::npos);
    fs::remove_all(folder);
}

TEST_CASE("a profile that cannot be saved fails the program with the reason")
{
    const Project project(R"({ "name": "T", "type": "ApplicationTicker" })");
    const fs::path file = writeTempFile("lens_profile_target_is_a_file.txt", "x");
    REQUIRE(registerEntityType("ApplicationTicker", &makeTicker, nullptr));
    const Run result = run(with(headlessNull, {"--project", project.file(), "--profile-out", (file / "inside").string(), "--frames", "3"}));
    CHECK(result.code == 1);
    CHECK(result.err.find("cannot be made") != std::string::npos);
    fs::remove(file);
}

TEST_CASE("the profile options without --profile-out are a usage error")
{
    const Run result = run(with(headlessNull, {"--profile-frames", "10"}));
    CHECK(result.code == 2);
    CHECK(result.err.find("--profile-out") != std::string::npos);
}

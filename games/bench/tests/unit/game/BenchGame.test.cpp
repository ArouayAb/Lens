// Tests of the runner, on the null backend: a whole quick run of a scene, and what it says when it is asked for something that is not there.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include "BenchGame.hpp"
#include "BenchSupport.hpp"

using namespace Bench;
using namespace BenchTest;

namespace {

    std::string readFile(const std::filesystem::path& path)
    {
        std::ifstream file(path);
        std::stringstream text;
        text << file.rdbuf();
        return text.str();
    }

    void give(BenchGame& game, std::vector<const char*> words)
    {
        for (size_t i = 0; i < words.size();) {
            const size_t taken = game.onOption(words.data() + i, words.size() - i);
            REQUIRE(taken > 0);
            i += taken;
        }
    }

} // namespace

TEST_CASE("the options of the benchmark are taken, and the others are left")
{
    BenchGame game;
    const char* mine[] = {"--preset", "low", "--quick"};
    CHECK(game.onOption(mine, 3) == 2);
    CHECK(game.onOption(mine + 2, 1) == 1);
    const char* other[] = {"--frames", "5"};
    CHECK(game.onOption(other, 2) == 0);
    CHECK(std::string(game.usage()).find("--resolution") != std::string::npos);
}

TEST_CASE("configuring sets the window, the preset and no settings file")
{
    BenchGame game;
    give(game, {"--resolution", "1440p", "--window", "borderless", "--preset", "high"});
    Lens::EngineConfig config;
    config.settingsFile = "/somewhere/player.json";
    game.onConfigure(config);
    CHECK(std::string(config.settingsFile).empty());
    CHECK(config.settings.graphics.windowSize.width == 2560);
    CHECK(config.settings.graphics.windowMode == Lens::WindowMode::Borderless);
    CHECK(config.settings.graphics.msaa == 4);
    CHECK(config.settings.graphics.vsync == Lens::VsyncMode::Off);
}

TEST_CASE("a quick run of the preview goes through its frames, measures them, writes the results and quits")
{
    const std::filesystem::path results = std::filesystem::temp_directory_path() / "lens_bench_test_results.json";
    std::filesystem::remove(results);
    const std::string resultsPath = results.string();
    BenchGame game;
    give(game, {"--quick", "--scene", "preview", "--seconds", "1", "--results", resultsPath.c_str(), "--assets", "/nowhere"});
    Lens::EngineConfig config;
    config.headless = true;
    config.device.backend = Lens::Backend::Null;
    config.audio.output = Lens::AudioOutput::None;
    game.onConfigure(config);
    auto engine = Lens::Engine::create(config);
    REQUIRE(engine);
    game.onStart(*engine, {"Lens benchmark", "/nowhere"}); // the models are not there: the scene says so and goes on without them
    int frames = 0;
    while (frame(*engine) && frames < 400) {
        game.onUpdate(0.016);
        ++frames;
    }
    game.onShutdown();
    CHECK(frames < 400); // the run asked the engine to quit
    REQUIRE(std::filesystem::exists(results));
    const std::string json = readFile(results);
    CHECK(json.find("\"name\": \"preview\"") != std::string::npos);
    CHECK(json.find("\"quick\": true") != std::string::npos);
    CHECK(json.find("\"preset\": \"ultra\"") != std::string::npos);
    CHECK(json.find("\"score\": null") != std::string::npos);
    std::filesystem::remove(results);
}

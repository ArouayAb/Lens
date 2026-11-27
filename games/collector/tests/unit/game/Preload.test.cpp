// Tests of Collector's Preload: the files of the palette read in the background, before the round is made.
#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <thread>
#include <string>
#include "game/CollectorGame.hpp"
#include "game/Preload.hpp"

#include "CollectorSupport.hpp"

using namespace Collector;
using namespace CollectorTest;

namespace {

    // Runs frames until the preload is done (a few seconds at most).
    bool waitFor(Lens::Engine& engine, Preload& preload)
    {
        for (int frame = 0; frame < 2000 && !preload.done(); ++frame) {
            runFrames(engine, 1);
            preload.update();
        }
        return preload.done();
    }

} // namespace

TEST_CASE("the palette lists the files it reads, and none without an asset folder")
{
    CHECK(Palette::files("").empty());
    const std::vector<PaletteFile> files = Palette::files(COLLECTOR_ASSET_DIR);
    CHECK(files.size() == 10); // seven pictures and three models
    int models = 0;
    for (const PaletteFile& file : files) {
        CHECK(std::filesystem::exists(file.path));
        models += file.model ? 1 : 0;
    }
    CHECK(models == 3);
}

TEST_CASE("with nothing to read a preload is done at once")
{
    auto engine = makeEngine();
    Preload preload(engine->assets(), Palette::files(""));
    CHECK(preload.total() == 0);
    CHECK(preload.done());
    CHECK(preload.error().empty());
}

TEST_CASE("every file the palette needs is in the list: with the files read first, making the palette needs none from the disk")
{
    // The files go into a folder of this test, are read in the background, and then taken away: a palette that asked for a file the list does not have would fail.
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / ("collector_preload_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::copy(COLLECTOR_ASSET_DIR, folder, std::filesystem::copy_options::recursive);

    auto engine = makeEngine();
    {
        Preload preload(engine->assets(), Palette::files(folder.string()));
        REQUIRE(preload.total() == 10);
        REQUIRE(waitFor(*engine, preload));
        CHECK(preload.loaded() == 10);
        CHECK(preload.error().empty());
        CHECK(engine->assets().pendingLoads() == 0);

        std::filesystem::remove_all(folder / "textures");
        std::filesystem::remove_all(folder / "models");
        RoundConfig config;
        config.assetDir = folder.string();
        const Round round(*engine, config); // throws if a file is read from the disk
        CHECK(engine->assets().findMaterial("collector.floor").valid());
        CHECK(engine->assets().findMaterial("collector.wall").valid());
    }
    std::filesystem::remove_all(folder);
}

TEST_CASE("a file that is not there makes the preload fail with its name")
{
    auto engine = makeEngine();
    Preload preload(engine->assets(), Palette::files("/definitely/not/here"));
    REQUIRE(waitFor(*engine, preload));
    CHECK(preload.loaded() < preload.total());
    CHECK(preload.error().find("not/here") != std::string::npos);
}

TEST_CASE("with --async-load the game shows a loading screen, makes the round when everything is read, and can be asked to quit while it loads")
{
    auto engine = makeEngine();
    CollectorGame game;
    const char* option[] = {"--async-load"};
    REQUIRE(game.onOption(option, 1) == 1);
    const char* assets[] = {"--assets", COLLECTOR_ASSET_DIR};
    REQUIRE(game.onOption(assets, 2) == 2);
    game.onStart(*engine, Lens::GameInfo{"Collector", ""});
    CHECK(engine->scene().find("Player") == Lens::NullEntityId); // not yet: the files are being read

    int frames = 0;
    while (frames < 2000 && engine->scene().find("Player") == Lens::NullEntityId) {
        REQUIRE(engine->beginFrame());
        game.onUpdate(0.016);
        engine->endFrame();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        ++frames;
    }
    CHECK(engine->scene().find("Player") != Lens::NullEntityId);
    game.onShutdown();

    // Asked to quit before the round was made: nothing to report, and nothing breaks.
    auto other = makeEngine();
    CollectorGame early;
    REQUIRE(early.onOption(option, 1) == 1);
    REQUIRE(early.onOption(assets, 2) == 2);
    early.onStart(*other, Lens::GameInfo{"Collector", ""});
    early.onShutdown();
}

// Tests of Collector's Palette.
#include <doctest/doctest.h>

#include "game/Palette.hpp"

#include "CollectorSupport.hpp"

using namespace Collector;
using namespace CollectorTest;

TEST_CASE("the floor texture is loaded from the asset folder")
{
    auto engine = makeEngine();
    GameConfig config;
    config.assetDir = COLLECTOR_ASSET_DIR;
    const Game game(*engine, config);

    CHECK(engine->assets().findMaterial("collector.floor").valid());
    const Lens::Entity floor = engine->scene().find("Floor");
    REQUIRE(floor != Lens::NullEntity);
    CHECK(engine->scene().hasMesh(floor));
    CHECK(engine->scene().meshRenderer(floor).material == engine->assets().findMaterial("collector.floor"));
}

TEST_CASE("without an asset folder the game makes a plain floor")
{
    auto engine = makeEngine();
    GameConfig config; // assetDir is empty
    const Game game(*engine, config);
    CHECK(engine->assets().findMaterial("collector.floor").valid());
}

TEST_CASE("a missing floor texture is reported with the file name")
{
    auto engine = makeEngine();
    GameConfig config;
    config.assetDir = "/definitely/not/here";
    CHECK_THROWS_WITH_AS(Game(*engine, config), doctest::Contains("floor_color.jpg"), Lens::Error);
}

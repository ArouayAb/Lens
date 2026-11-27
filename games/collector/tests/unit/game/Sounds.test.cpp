// Tests of Collector's Sounds.
#include <doctest/doctest.h>

#include "game/Sounds.hpp"

#include "CollectorSupport.hpp"

using namespace Collector;
using namespace CollectorTest;

TEST_CASE("the sounds of the game are loaded from the asset folder, and the music is streamed")
{
    auto engine = makeEngine();
    const Sounds sounds = Sounds::create(engine->assets(), COLLECTOR_ASSET_DIR);
    CHECK(sounds.available());
    for (const Lens::SoundHandle sound : {sounds.coin, sounds.hit, sounds.win, sounds.lose, sounds.crate, sounds.music}) {
        CHECK(sound.valid());
        CHECK(engine->assets().soundDuration(sound) > 0.1f);
    }
    CHECK(engine->assets().findSound("collector.coin") == sounds.coin);
    CHECK(engine->assets().soundDuration(sounds.music) > 30.0f); // a song, not a blip
    CHECK(Sounds::create(engine->assets(), COLLECTOR_ASSET_DIR).coin == sounds.coin); // loaded again: the same sounds
}

TEST_CASE("without an asset folder there are no sounds, and playing none does nothing")
{
    auto engine = makeEngine();
    const Sounds sounds = Sounds::create(engine->assets(), "");
    CHECK_FALSE(sounds.available());
    CHECK_FALSE(sounds.coin.valid());
    Sounds::play(engine->audio(), sounds.coin);
    CHECK(engine->audio().playingCount() == 0);
}

TEST_CASE("an asset folder without the sounds is reported")
{
    auto engine = makeEngine();
    CHECK_THROWS_AS(static_cast<void>(Sounds::create(engine->assets(), "/no/such/folder")), Lens::Error);
}

TEST_CASE("a sound is played once, in both ears")
{
    auto engine = makeEngine();
    const Sounds sounds = Sounds::create(engine->assets(), COLLECTOR_ASSET_DIR);
    Sounds::play(engine->audio(), sounds.coin, 0.5f);
    CHECK(engine->audio().playingCount() == 1);
}

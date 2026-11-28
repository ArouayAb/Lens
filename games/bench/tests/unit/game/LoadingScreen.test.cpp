// Tests of the loading screen: it draws on the canvas without trouble, whatever it is told.
#include <doctest/doctest.h>

#include "BenchSupport.hpp"
#include "LoadingScreen.hpp"

using namespace Bench;
using namespace BenchTest;

TEST_CASE("the loading screen draws at the start, in the middle and at the end, with and without text")
{
    auto engine = makeEngine();
    LoadingInfo info;
    for (const float fraction : {0.0f, 0.37f, 1.0f, -1.0f, 5.0f}) {
        info.fraction = fraction;
        CHECK_NOTHROW(drawLoadingScreen(engine->canvas(), info));
    }
    info.scene = "cove";
    info.label = "Ship: the galleon";
    info.footer = "Apple M4 Pro   1080p windowed   preset ultra";
    CHECK_NOTHROW(drawLoadingScreen(engine->canvas(), info));
    LoadingInfo empty;
    empty.title.clear();
    CHECK_NOTHROW(drawLoadingScreen(engine->canvas(), empty));
    CHECK(frame(*engine)); // the frames that follow go on
}

TEST_CASE("the loading info starts with the title of the benchmark and nothing done")
{
    const LoadingInfo info;
    CHECK(info.title == "LENS BENCHMARK");
    CHECK(info.fraction == 0.0f);
    CHECK(info.scene.empty());
}

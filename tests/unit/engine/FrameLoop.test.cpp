// Tests of FrameLoop: the frame counter, the time, and the request to quit.
#include <doctest/doctest.h>

#include "engine/FrameLoop.hpp"

using namespace Lens::Internal;

TEST_CASE("a new frame loop is at frame 0, time 0, and not asked to quit")
{
    const FrameLoop loop(false, 0.0);
    CHECK(loop.frameCount() == 0);
    CHECK(loop.time() == 0.0);
    CHECK(loop.deltaTime() == 0.0);
    CHECK_FALSE(loop.quitRequested());
}

TEST_CASE("with a fixed time, time() is that time at every frame, and the first frame has no delta")
{
    FrameLoop loop(true, 2.5);
    loop.advance();
    CHECK(loop.time() == 2.5);
    CHECK(loop.deltaTime() == 0.0); // nothing came before the first tick
    loop.finishFrame();
    loop.advance();
    CHECK(loop.time() == 2.5);
}

TEST_CASE("with the real clock, time never goes backwards and the delta is never negative")
{
    FrameLoop loop(false, 0.0);
    loop.advance();
    const double first = loop.time();
    loop.finishFrame();
    loop.advance();
    CHECK(loop.time() >= first);
    CHECK(loop.deltaTime() >= 0.0);
}

TEST_CASE("frames are counted when they are finished, not when they start")
{
    FrameLoop loop(true, 0.0);
    loop.advance();
    CHECK(loop.frameCount() == 0);
    loop.finishFrame();
    loop.finishFrame();
    CHECK(loop.frameCount() == 2);
}

TEST_CASE("a request to quit stays")
{
    FrameLoop loop(true, 0.0);
    loop.requestQuit();
    CHECK(loop.quitRequested());
    loop.advance();
    loop.finishFrame();
    CHECK(loop.quitRequested());
}

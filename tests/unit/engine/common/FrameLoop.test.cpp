// Tests of FrameLoop: the frame counter, the time, and the request to quit.
#include <doctest/doctest.h>

#include <chrono>
#include <thread>
#include "engine/common/FrameLoop.hpp"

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

TEST_CASE("the fixed steps a frame owes follow the time that passed, at most the most allowed, and the rest is let go")
{
    FrameLoop loop(false, 0.0, 0.001, 3); // a step of a millisecond, three at most
    loop.advance();
    CHECK(loop.fixedStep() == doctest::Approx(0.001));
    std::this_thread::sleep_for(std::chrono::milliseconds(40)); // forty steps are owed...
    loop.advance();
    CHECK(loop.takeFixedSteps() == 3);                          // ...but three is the most
    CHECK(loop.takeFixedSteps() == 0);                          // and the rest is not owed any more
}

TEST_CASE("a frame that took less than a step owes none, and the time carries over to the next")
{
    FrameLoop loop(false, 0.0, 1000.0, 8); // a step of a thousand seconds: never
    loop.advance();
    loop.advance();
    CHECK(loop.takeFixedSteps() == 0);

    FrameLoop quick(false, 0.0, 0.01, 8);
    quick.advance();
    std::this_thread::sleep_for(std::chrono::milliseconds(35));
    quick.advance();
    const int first = quick.takeFixedSteps();
    CHECK(first >= 3);
    CHECK(first <= 8);
    quick.advance(); // almost no time: what was left over from the 35 milliseconds may or may not make one more step, but no more than that
    CHECK(quick.takeFixedSteps() <= 1);
}

TEST_CASE("a step that makes no sense becomes the default, and so does a limit that makes no sense")
{
    FrameLoop loop(true, 0.0, -1.0, 0);
    CHECK(loop.fixedStep() == doctest::Approx(1.0 / 60.0));
    loop.advance();
    CHECK(loop.takeFixedSteps() <= 1);
}

TEST_CASE("the time scale slows the fixed steps down, stops them at 0, and a step of another length is used from the next frame")
{
    FrameLoop paused(false, 0.0, 0.001, 8);
    paused.setFixedStep(0.001, 0.0);
    paused.advance();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    paused.advance();
    CHECK(paused.takeFixedSteps() == 0); // time stands still for the physics

    FrameLoop slow(false, 0.0, 0.001, 1000);
    slow.setFixedStep(0.001, 0.1);
    slow.advance();
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    slow.advance();
    const int steps = slow.takeFixedSteps();
    CHECK(steps >= 2);  // 60 milliseconds at a tenth of the speed is about 6 steps of a millisecond
    CHECK(steps <= 12);

    FrameLoop longer(false, 0.0, 0.001, 8);
    longer.setFixedStep(0.5, 1.0);
    CHECK(longer.fixedStep() == doctest::Approx(0.5));
    longer.setFixedStep(-1.0, -1.0); // nonsense: the default step, and no time
    CHECK(longer.fixedStep() == doctest::Approx(1.0 / 60.0));
}

TEST_CASE("how far into the next step the frame is, from 0 to 1, for the pictures between steps")
{
    FrameLoop loop(false, 0.0, 0.01, 8);
    CHECK(loop.fixedAlpha() == 0.0f);
    loop.advance();
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
    loop.advance();
    const int steps = loop.takeFixedSteps();
    CHECK(steps >= 2);
    CHECK(loop.fixedAlpha() >= 0.0f);
    CHECK(loop.fixedAlpha() <= 1.0f);

    FrameLoop slow(false, 0.0, 1000.0, 8); // a step of a thousand seconds: a few milliseconds are a hair of it
    slow.advance();
    slow.advance();
    CHECK(slow.fixedAlpha() < 0.001f);
}

TEST_CASE("with a manual delta every frame lasts exactly that long, the first too, and time is the sum")
{
    FrameLoop loop(false, 0.0);
    loop.setManualDelta(0.25);
    for (int frame = 1; frame <= 4; ++frame) {
        loop.advance();
        CHECK(loop.deltaTime() == 0.25);
        CHECK(loop.time() == 0.25 * frame);
        loop.finishFrame();
    }
    CHECK(loop.manualDelta().value() == 0.25);
}

TEST_CASE("a manual delta feeds the fixed steps the same way every run")
{
    auto steps = [] {
        FrameLoop loop(false, 0.0, 1.0 / 60.0);
        loop.setManualDelta(1.0 / 30.0);
        int total = 0;
        for (int frame = 0; frame < 10; ++frame) {
            loop.advance();
            total += loop.takeFixedSteps();
            loop.finishFrame();
        }
        return total;
    };
    CHECK(steps() == 20); // two fixed steps for each frame of 1/30 s
    CHECK(steps() == steps());
}

TEST_CASE("going back to the real clock gives a delta that is the real time since the last frame, not the manual one")
{
    FrameLoop loop(false, 0.0);
    loop.setManualDelta(5.0);
    loop.advance();
    loop.finishFrame();
    loop.setManualDelta(std::nullopt);
    loop.advance();
    CHECK(loop.deltaTime() < 1.0);
    CHECK_FALSE(loop.manualDelta().has_value());
}

TEST_CASE("a manual delta that is zero or negative is the real clock")
{
    FrameLoop loop(false, 0.0);
    loop.setManualDelta(0.0);
    CHECK_FALSE(loop.manualDelta().has_value());
    loop.setManualDelta(-1.0);
    CHECK_FALSE(loop.manualDelta().has_value());
}

TEST_CASE("with a fixed time and a manual delta, time() stays the fixed time and the delta is the manual one")
{
    FrameLoop loop(true, 2.5);
    loop.setManualDelta(0.1);
    loop.advance();
    CHECK(loop.time() == 2.5);
    CHECK(loop.deltaTime() == 0.1);
}

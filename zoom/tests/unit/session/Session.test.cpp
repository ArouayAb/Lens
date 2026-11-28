// Tests of the session: running, pausing and stepping decide what the engine does at the start of each frame; a step is exact, cancellable and cannot be interrupted by pause or run.
#include <doctest/doctest.h>

#include <memory>
#include "zoom/server/session/Session.hpp"

using namespace Zoom;
using Kind = Session::Tick::Kind;

TEST_CASE("a new session runs by itself, with no seed and the real clock")
{
    Session session;
    CHECK(session.mode() == RunMode::Running);
    CHECK(session.seed() == 0);
    CHECK_FALSE(session.fixedDelta().has_value());
    CHECK(session.atFrameStart(0).kind == Kind::Proceed);
    CHECK(session.atFrameStart(500).kind == Kind::Proceed);
}

TEST_CASE("paused holds every frame start until it is told to run")
{
    Session session;
    CHECK(session.pause());
    CHECK(session.mode() == RunMode::Paused);
    for (uint64_t frame = 0; frame < 5; ++frame) CHECK(session.atFrameStart(frame).kind == Kind::Hold);
    CHECK(session.run());
    CHECK(session.atFrameStart(5).kind == Kind::Proceed);
}

TEST_CASE("a step runs exactly its frames and then holds, counted from the frame it started at")
{
    Session session;
    session.pause();
    const auto cancelled = std::make_shared<std::atomic<bool>>(false);
    REQUIRE(session.step(10, 3, 77, cancelled));
    CHECK(session.mode() == RunMode::Stepping);
    for (uint64_t frame : {10u, 11u, 12u}) CHECK(session.atFrameStart(frame).kind == Kind::Proceed); // frames 10, 11 and 12 run
    const auto done = session.atFrameStart(13);
    CHECK(done.kind == Kind::StepFinished);
    CHECK(done.owner == 77);
    CHECK(done.framesDone == 3);
    CHECK(done.framesTotal == 3);
    CHECK(session.mode() == RunMode::Paused);
    CHECK(session.atFrameStart(13).kind == Kind::Hold); // and it stays held
}

TEST_CASE("a step needs a paused session and at least one frame")
{
    const auto cancelled = std::make_shared<std::atomic<bool>>(false);
    Session running;
    CHECK_FALSE(running.step(0, 5, 1, cancelled));
    Session paused;
    paused.pause();
    CHECK_FALSE(paused.step(0, 0, 1, cancelled));
    CHECK(paused.mode() == RunMode::Paused);
    CHECK(paused.step(0, 1, 1, cancelled));
    CHECK_FALSE(paused.step(0, 1, 2, cancelled)); // not while another is running
}

TEST_CASE("pause and run are refused while a step is running, so a step cannot be interrupted")
{
    Session session;
    session.pause();
    const auto cancelled = std::make_shared<std::atomic<bool>>(false);
    REQUIRE(session.step(0, 4, 1, cancelled));
    CHECK_FALSE(session.pause());
    CHECK_FALSE(session.run());
    CHECK(session.mode() == RunMode::Stepping);
}

TEST_CASE("a cancelled step stops at the next frame start with the frames it did, and the session is paused")
{
    Session session;
    session.pause();
    auto cancelled = std::make_shared<std::atomic<bool>>(false);
    REQUIRE(session.step(100, 50, 9, cancelled));
    CHECK(session.atFrameStart(100).kind == Kind::Proceed);
    CHECK(session.atFrameStart(101).kind == Kind::Proceed);
    *cancelled = true;
    const auto stopped = session.atFrameStart(102);
    CHECK(stopped.kind == Kind::StepCancelled);
    CHECK(stopped.owner == 9);
    CHECK(stopped.framesDone == 2);
    CHECK(session.mode() == RunMode::Paused);
}

TEST_CASE("a long step reports progress every 30 frames, and a short one never does")
{
    Session session;
    session.pause();
    const auto cancelled = std::make_shared<std::atomic<bool>>(false);
    REQUIRE(session.step(0, 100, 1, cancelled));
    int reports = 0;
    for (uint64_t frame = 0; frame < 100; ++frame) {
        const auto tick = session.atFrameStart(frame);
        REQUIRE(tick.kind == Kind::Proceed);
        if (tick.progress) {
            ++reports;
            CHECK(tick.framesDone % 30 == 0);
        }
    }
    CHECK(reports == 3); // after 30, 60 and 90 frames
    CHECK(session.atFrameStart(100).kind == Kind::StepFinished);

    REQUIRE(session.step(100, 59, 2, cancelled));
    for (uint64_t frame = 100; frame < 159; ++frame) CHECK_FALSE(session.atFrameStart(frame).progress);
}

TEST_CASE("the seed and the clock are kept, whatever the mode")
{
    Session session;
    session.setSeed(1ull << 60);
    session.setFixedDelta(1.0 / 60.0);
    session.pause();
    CHECK(session.seed() == (1ull << 60));
    CHECK(session.fixedDelta().value() == doctest::Approx(1.0 / 60.0));
    session.setFixedDelta(std::nullopt);
    CHECK_FALSE(session.fixedDelta().has_value());
}

TEST_CASE("every mode has a name")
{
    CHECK(std::string(runModeName(RunMode::Running)) == "running");
    CHECK(std::string(runModeName(RunMode::Paused)) == "paused");
    CHECK(std::string(runModeName(RunMode::Stepping)) == "stepping");
}

TEST_CASE("a session is Armed until a client chooses another mode, and keeps the mode whatever the run state")
{
    Session session;
    CHECK(session.inspectMode() == InspectMode::Armed);
    session.setInspectMode(InspectMode::Watch);
    session.pause();
    CHECK(session.inspectMode() == InspectMode::Watch);
    session.run();
    CHECK(session.inspectMode() == InspectMode::Watch);
    session.setInspectMode(InspectMode::Deep);
    CHECK(session.inspectMode() == InspectMode::Deep);
}

// Tests of ProfilerImpl: the scopes of a frame, how they nest, what a reader sees while a frame is running, and what happens when there are too many.
#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>
#include "engine/profiling/ProfilerImpl.hpp"
#include "util/diagnostics/Errors.hpp"
#include "data/TestResources.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    void wait(int milliseconds)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
    }

} // namespace

TEST_CASE("a profiler that is off records nothing")
{
    ProfilerImpl profiler;
    profiler.startFrame(false);
    CHECK_FALSE(profiler.enabled());
    {
        LENS_PROFILE(profiler, "Ignored");
    }
    profiler.finishFrame();
    CHECK(profiler.scopeCount() == 0);
    CHECK(profiler.droppedScopes() == 0);
}

TEST_CASE("scopes come back in the order they began, with their depth, start and duration")
{
    ProfilerImpl profiler;
    profiler.startFrame(true);
    {
        LENS_PROFILE(profiler, "Outer");
        wait(2);
        {
            LENS_PROFILE(profiler, "Inner");
            wait(2);
        }
        LENS_PROFILE(profiler, "Second");
    }
    {
        LENS_PROFILE(profiler, "Next");
    }
    profiler.finishFrame();

    REQUIRE(profiler.scopeCount() == 4);
    const ProfileScopeRecord* scopes = profiler.scopes();
    CHECK(std::string(scopes[0].name) == "Outer");
    CHECK(scopes[0].depth == 0);
    CHECK(std::string(scopes[1].name) == "Inner");
    CHECK(scopes[1].depth == 1);
    CHECK(std::string(scopes[2].name) == "Second");
    CHECK(scopes[2].depth == 1);
    CHECK(std::string(scopes[3].name) == "Next");
    CHECK(scopes[3].depth == 0);

    CHECK(scopes[1].durationMs >= 1.5);                                    // it waited 2 ms
    CHECK(scopes[0].durationMs >= scopes[1].durationMs + 1.5);             // the outer scope holds the inner one and its own wait
    CHECK(scopes[1].startMs >= scopes[0].startMs + 1.5);                   // the inner one began after the outer one's wait
    CHECK(scopes[1].startMs + scopes[1].durationMs <= scopes[0].startMs + scopes[0].durationMs + 0.001); // and ended inside it
    CHECK(scopes[3].startMs >= scopes[0].startMs + scopes[0].durationMs - 0.001);
}

TEST_CASE("the list of the last finished frame stays the same while the next frame is being recorded")
{
    ProfilerImpl profiler;
    profiler.startFrame(true);
    {
        LENS_PROFILE(profiler, "First frame");
    }
    profiler.finishFrame();

    profiler.startFrame(true);
    {
        LENS_PROFILE(profiler, "Second frame A");
    }
    {
        LENS_PROFILE(profiler, "Second frame B");
    }
    REQUIRE(profiler.scopeCount() == 1); // the second frame is not finished: a reader still sees the first
    CHECK(std::string(profiler.scopes()[0].name) == "First frame");

    profiler.finishFrame();
    REQUIRE(profiler.scopeCount() == 2);
    CHECK(std::string(profiler.scopes()[0].name) == "Second frame A");
}

TEST_CASE("a frame starts again from its own start: the times are from the start of that frame")
{
    ProfilerImpl profiler;
    profiler.startFrame(true);
    wait(5);
    profiler.finishFrame();

    profiler.startFrame(true);
    {
        LENS_PROFILE(profiler, "Early");
    }
    profiler.finishFrame();
    REQUIRE(profiler.scopeCount() == 1);
    CHECK(profiler.scopes()[0].startMs < 4.0); // not 5 ms and more after the earlier frame began
}

TEST_CASE("turning it off takes effect at the next frame and clears what a reader sees")
{
    ProfilerImpl profiler;
    profiler.startFrame(true);
    {
        LENS_PROFILE(profiler, "Recorded");
    }
    profiler.finishFrame();
    REQUIRE(profiler.scopeCount() == 1);

    profiler.startFrame(false);
    CHECK_FALSE(profiler.enabled());
    {
        LENS_PROFILE(profiler, "Not recorded");
    }
    profiler.finishFrame();
    CHECK(profiler.scopeCount() == 0);
}

TEST_CASE("scopes still open when the frame finishes end there")
{
    ProfilerImpl profiler;
    profiler.startFrame(true);
    profiler.begin("Left open");
    wait(2);
    profiler.finishFrame();

    REQUIRE(profiler.scopeCount() == 1);
    CHECK(profiler.scopes()[0].durationMs >= 1.5);
}

TEST_CASE("an end with no begin is ignored, and a scope from an earlier frame cannot end one of the next")
{
    ProfilerImpl profiler;
    profiler.startFrame(true);
    profiler.end(); // nothing is open
    profiler.begin("Open");
    profiler.startFrame(true); // the frame the scope began in is over
    profiler.begin("New");
    profiler.end();            // ends "New"
    profiler.end();            // the old scope's end: nothing is open
    profiler.finishFrame();

    REQUIRE(profiler.scopeCount() == 1);
    CHECK(std::string(profiler.scopes()[0].name) == "New");
}

TEST_CASE("scopes beyond the most a frame holds are counted and left out, and the ones that fit keep their shape")
{
    ProfilerImpl profiler;
    profiler.startFrame(true);
    profiler.begin("Outer");
    for (size_t i = 0; i < Profiler::maxScopes + 10; ++i) {
        profiler.begin("Filler");
        profiler.end();
    }
    profiler.end(); // the outer scope was recorded: this ends it, not one of the dropped
    profiler.finishFrame();

    CHECK(profiler.scopeCount() == Profiler::maxScopes);
    CHECK(profiler.droppedScopes() == 11);
    CHECK(std::string(profiler.scopes()[0].name) == "Outer");
    CHECK(profiler.scopes()[0].durationMs >= profiler.scopes()[1].durationMs);
}

TEST_CASE("a dropped scope that has scopes inside it ends where it should")
{
    ProfilerImpl profiler;
    profiler.startFrame(true);
    for (size_t i = 0; i < Profiler::maxScopes; ++i) {
        profiler.begin("Filler");
        profiler.end();
    }
    profiler.begin("Dropped outer");
    profiler.begin("Dropped inner");
    profiler.end();
    profiler.end();
    profiler.finishFrame();

    CHECK(profiler.scopeCount() == Profiler::maxScopes);
    CHECK(profiler.droppedScopes() == 2);
}

TEST_CASE("a null name is recorded as an empty one, and a null profiler pointer does nothing")
{
    ProfilerImpl profiler;
    profiler.startFrame(true);
    profiler.begin(nullptr);
    profiler.end();
    {
        ProfileScope nothing(static_cast<Profiler*>(nullptr), "Nobody listens");
    }
    profiler.finishFrame();

    REQUIRE(profiler.scopeCount() == 1);
    CHECK(std::string(profiler.scopes()[0].name).empty());
}

TEST_CASE("frames go into the history with their time and the figures of the engine, while the profiler is on")
{
    ProfilerImpl profiler;
    EngineStats stats;
    stats.frame = 7;
    stats.stages.record = 1.5;
    stats.drawCalls = 12;
    stats.triangles = 3400;
    stats.physics.bodies = 9;
    stats.gpuPassCount = 1;
    stats.gpuPasses[0].milliseconds = 2.5;

    profiler.startFrame(true);
    wait(3);
    profiler.finishFrame(stats);

    REQUIRE(profiler.historyCount() == 1);
    const FrameSample& sample = profiler.historyAt(0);
    CHECK(sample.frame == 7);
    CHECK(sample.frameMs >= 2.5); // it waited 3 ms since the frame started
    CHECK(sample.stages.record == 1.5);
    CHECK(sample.gpuMs == 2.5);
    CHECK(sample.drawCalls == 12);
    CHECK(sample.triangles == 3400);
    CHECK(sample.physics.bodies == 9);
    CHECK(sample.scopeCount == 0);
}

TEST_CASE("frames of a profiler that is off do not go into the history")
{
    ProfilerImpl profiler;
    profiler.startFrame(false);
    profiler.finishFrame();
    CHECK(profiler.historyCount() == 0);
}

TEST_CASE("a slow frame becomes a hitch with its scopes, and the settings decide how many frames are kept and what is slow")
{
    ProfilerImpl profiler;
    profiler.configure(100, 50.0);
    for (uint64_t frame = 1; frame <= 5; ++frame) {
        profiler.startFrame(true);
        {
            LENS_PROFILE(profiler, "Work");
            if (frame == 3) wait(80);
        }
        EngineStats stats;
        stats.frame = frame;
        profiler.finishFrame(stats);
    }

    REQUIRE(profiler.hitchCount() == 1);
    const HitchCapture& capture = profiler.hitchAt(0);
    CHECK(capture.frame == 3);
    CHECK(capture.frameMs >= 79.0);
    CHECK(capture.thresholdMs == 50.0);
    REQUIRE(capture.frameCount == 5);
    const CapturedFrame& slowFrame = capture.frames[capture.hitchIndex];
    REQUIRE(slowFrame.sample.scopeCount == 1);
    CHECK(std::string(slowFrame.scopes[0].name) == "Work");
    CHECK(slowFrame.scopes[0].durationMs >= 79.0);

    profiler.configure(2, 50.0);
    CHECK(profiler.historyCount() == 2);
}

TEST_CASE("a recording keeps every frame after the warm-up, with its scopes")
{
    ProfilerImpl profiler;
    CHECK_FALSE(profiler.isRecording());
    profiler.startRecording(2);
    CHECK(profiler.isRecording());
    for (uint64_t frame = 1; frame <= 6; ++frame) {
        profiler.startFrame(true);
        {
            LENS_PROFILE(profiler, "Work");
        }
        EngineStats stats;
        stats.frame = frame;
        profiler.finishFrame(stats);
    }
    CHECK(profiler.recordedFrames() == 4);

    profiler.stopRecording();
    profiler.startFrame(true);
    profiler.finishFrame();
    CHECK(profiler.recordedFrames() == 4);
    CHECK_FALSE(profiler.isRecording());
}

TEST_CASE("a profiler that is off records nothing, even while a recording is started")
{
    ProfilerImpl profiler;
    profiler.startRecording(0);
    profiler.startFrame(false);
    profiler.finishFrame();
    CHECK(profiler.recordedFrames() == 0);
}

TEST_CASE("saving writes the files with what the engine says about itself, and an empty recording is an error with a message")
{
    ProfilerImpl profiler;
    profiler.setInfoProvider([] {
        ProfileRunInfo info;
        info.engineVersion = "1.2.3";
        info.gpu = "Some GPU";
        return info;
    });
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / LensTest::uniqueName("lens_profiler_save");

    profiler.startRecording(0);
    CHECK_FALSE(profiler.save(folder.string().c_str()));
    CHECK(std::string(Lens::lastError()).find("nothing was recorded") != std::string::npos);

    profiler.startFrame(true);
    profiler.finishFrame();
    CHECK(profiler.save(folder.string().c_str()));
    CHECK(std::filesystem::exists(folder / "summary.json"));
    std::filesystem::remove_all(folder);

    CHECK_FALSE(profiler.save(nullptr));
    CHECK_FALSE(profiler.save(""));
}

TEST_CASE("the profiler says what a hitch is right now: the setting, or what it worked out, or nothing yet")
{
    ProfilerImpl profiler;
    CHECK(profiler.hitchThresholdMs() == 0.0);

    profiler.configure(100, 25.0);
    profiler.startFrame(true);
    profiler.finishFrame();
    CHECK(profiler.hitchThresholdMs() == 25.0);

    ProfilerImpl automatic;
    automatic.configure(100, 0.0);
    for (int i = 0; i < 40; ++i) {
        automatic.startFrame(true);
        automatic.finishFrame();
    }
    CHECK(automatic.hitchThresholdMs() == doctest::Approx(HitchDetector::minimumAutomaticMs)); // frames this short: the floor
}

TEST_CASE("a scope says how many allocations were made inside it, in a build that counts them, and an inner scope's are part of the outer one's")
{
    ProfilerImpl profiler;
    profiler.startFrame(true);
    profiler.begin("Outer");
    std::vector<int*> blocks;
    blocks.reserve(8); // one allocation, in Outer
    profiler.begin("Inner");
    for (int i = 0; i < 5; ++i) blocks.push_back(new int(i)); // five, in Inner
    profiler.end();
    profiler.end();
    profiler.begin("Quiet");
    profiler.end();
    profiler.finishFrame();
    for (int* block : blocks) delete block;

    REQUIRE(profiler.scopeCount() == 3);
    const ProfileScopeRecord* scopes = profiler.scopes();
#if LENS_COUNT_ALLOCATIONS
    CHECK(scopes[1].allocations == 5);
    CHECK(scopes[0].allocations == 6);
    CHECK(scopes[2].allocations == 0);
#else
    CHECK(scopes[0].allocations == 0);
    CHECK(scopes[1].allocations == 0);
#endif
}

TEST_CASE("frames go into the history with what they allocated")
{
    ProfilerImpl profiler;
    EngineStats stats;
    stats.allocations.counted = true;
    stats.allocations.allocations = 250;
    stats.allocations.bytes = 8192;
    profiler.startFrame(true);
    profiler.finishFrame(stats);
    REQUIRE(profiler.historyCount() == 1);
    CHECK(profiler.historyAt(0).allocations == 250);
    CHECK(profiler.historyAt(0).allocatedBytes == 8192);
}

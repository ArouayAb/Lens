// Tests of ProfilerImpl: the scopes of a frame, how they nest, what a reader sees while a frame is running, and what happens when there are too many.
#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>
#include "engine/profiling/ProfilerImpl.hpp"
#include "engine/telemetry/Telemetry.hpp"
#include "util/diagnostics/AllocationCounter.hpp"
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

// --- Over the telemetry core ---

namespace {

    // A sink that keeps what the core gave it, to show that the profiler's spans are in the one stream everything reads.
    class SpanCounter final : public Sink {
    public:
        size_t frames = 0;
        size_t spans = 0;
        void frameEnded(const FrameStore::FrameView& frame) override
        {
            ++frames;
            for (size_t i = 0; i < frame.size(); ++i) spans += frame[i].kind == SignalKind::Span ? 1 : 0;
        }
    };

} // namespace

TEST_CASE("a scope is a span on a topic named after it, made the first time the name is seen")
{
    Telemetry core;
    ProfilerImpl profiler(core);
    CHECK(core.topics().size() == 0);
    profiler.startFrame(true);
    profiler.begin("Physics step");
    profiler.end();
    profiler.begin("Physics step");
    profiler.end();
    profiler.begin("Render");
    profiler.end();
    profiler.finishFrame();
    REQUIRE(core.topics().size() == 2);
    const Topic* topic = core.topics().find("Physics step");
    REQUIRE(topic != nullptr);
    CHECK(topic->kind() == SignalKind::Span);
    CHECK(topic->owner() == "profiler");
    CHECK(profiler.scopeCount() == 3);
}

TEST_CASE("the same text at two addresses is one topic")
{
    Telemetry core;
    ProfilerImpl profiler(core);
    const std::string first = "Same text";
    const std::string second = "Same text";
    profiler.startFrame(true);
    profiler.begin(first.c_str());
    profiler.end();
    profiler.begin(second.c_str());
    profiler.end();
    profiler.finishFrame();
    CHECK(core.topics().size() == 1);
    CHECK(profiler.scopeCount() == 2);
}

TEST_CASE("the spans of the profiler are in the core's stream: another sink sees them")
{
    Telemetry core;
    ProfilerImpl profiler(core);
    SpanCounter other;
    core.addSink(other);
    for (int frame = 0; frame < 3; ++frame) {
        profiler.startFrame(true);
        LENS_PROFILE(profiler, "A");
        LENS_PROFILE(profiler, "B");
        profiler.finishFrame();
    }
    CHECK(other.frames == 3);
    CHECK(other.spans == 6);
    core.removeSink(other);
}

TEST_CASE("the profiler's setting decides its topics, not the engine's mode, and a scope seen in the middle of a frame is recorded at once")
{
    Telemetry core;
    ProfilerImpl profiler(core);
    core.setMode(TelemetryMode::Deep);
    profiler.startFrame(false);
    profiler.begin("Late");
    profiler.end();
    profiler.finishFrame();
    CHECK(profiler.scopeCount() == 0);

    profiler.startFrame(true);
    profiler.begin("Late");
    profiler.end();
    profiler.finishFrame();
    CHECK(profiler.scopeCount() == 1);

    core.setMode(TelemetryMode::Off);
    profiler.startFrame(true);
    profiler.begin("Late");
    profiler.end();
    profiler.finishFrame();
    CHECK(profiler.scopeCount() == 1); // the engine's mode does not turn the profiler off

    profiler.startFrame(false);
    profiler.begin("Late");
    profiler.end();
    profiler.finishFrame();
    CHECK(profiler.scopeCount() == 0);
    CHECK_FALSE(core.topics().find("Late")->on()); // pinned off with the setting
}

TEST_CASE("a profiler that is off makes no topic, stores nothing and allocates nothing")
{
    Telemetry core;
    ProfilerImpl profiler(core);
    profiler.startFrame(false);
    profiler.finishFrame();
#if LENS_COUNT_ALLOCATIONS
    const AllocationTotals before = allocationTotals();
#endif
    for (uint64_t frame = 0; frame < 200; ++frame) {
        profiler.startFrame(false);
        for (int i = 0; i < 50; ++i) {
            LENS_PROFILE(profiler, "Never");
        }
        profiler.finishFrame();
    }
#if LENS_COUNT_ALLOCATIONS
    CHECK(allocationTotals().allocations == before.allocations);
#endif
    CHECK(core.topics().size() == 0);
    CHECK(core.store().frameAt(core.store().frameCount() - 1).size() == 0);
}

TEST_CASE("a steady frame with the profiler on allocates nothing once its scopes have been seen")
{
    Telemetry core;
    ProfilerImpl profiler(core);
    const auto frame = [&profiler] {
        profiler.startFrame(true);
        {
            LENS_PROFILE(profiler, "Outer");
            LENS_PROFILE(profiler, "Inner");
        }
        profiler.finishFrame();
    };
    for (size_t i = 0; i < Profiler::contextFrames + 3; ++i) frame(); // the history keeps a few frames, each makes its room the first time it is used
#if LENS_COUNT_ALLOCATIONS
    const AllocationTotals before = allocationTotals();
    for (int i = 0; i < 100; ++i) frame();
    CHECK(allocationTotals().allocations == before.allocations);
#endif
}

TEST_CASE("a name the core refuses is not recorded, its end is matched, and the scopes inside it are")
{
    Telemetry core;
    ProfilerImpl profiler(core);
    profiler.startFrame(true);
    profiler.begin("caf\xC3\xA9"); // not printable ASCII
    profiler.begin("Inside");
    profiler.end();
    profiler.end();                  // the refused scope's end
    profiler.begin("After");
    profiler.end();
    profiler.finishFrame();
    REQUIRE(profiler.scopeCount() == 2);
    CHECK(std::string(profiler.scopes()[0].name) == "Inside");
    CHECK(std::string(profiler.scopes()[1].name) == "After");
    CHECK(profiler.scopes()[1].depth == 0);
    CHECK(profiler.droppedScopes() == 1);
}

TEST_CASE("more different scope names than the core has topics are counted as dropped, and the others still work")
{
    Telemetry core;
    ProfilerImpl profiler(core);
    std::vector<std::string> names;
    for (size_t i = 0; i < TopicRegistry::maxTopics + 5; ++i) names.push_back("Scope " + std::to_string(i));
    profiler.startFrame(true);
    for (const std::string& name : names) {
        profiler.begin(name.c_str());
        profiler.end();
    }
    profiler.begin("Scope 0");
    profiler.end();
    profiler.finishFrame();
    CHECK(core.topics().size() == TopicRegistry::maxTopics);
    CHECK(profiler.droppedScopes() == 5);
    CHECK(profiler.scopeCount() == TopicRegistry::maxTopics + 1);
}

TEST_CASE("a profiler goes away without leaving a sink behind")
{
    Telemetry core;
    {
        ProfilerImpl profiler(core);
        CHECK(core.sinkCount() == 1);
    }
    CHECK(core.sinkCount() == 0);
    core.beginFrame(0);
    core.endFrame(); // nothing is called
}

TEST_CASE("finishing a frame that was never started leaves a reader nothing")
{
    ProfilerImpl profiler;
    profiler.startFrame(true);
    profiler.begin("Once");
    profiler.end();
    profiler.finishFrame();
    REQUIRE(profiler.scopeCount() == 1);
    profiler.finishFrame(); // no frame is running
    CHECK(profiler.scopeCount() == 0);
}

TEST_CASE("a scope named like the topic of unnamed scopes is not mistaken for it, in either order")
{
    for (const bool unnamedFirst : {true, false}) {
        Telemetry core;
        ProfilerImpl profiler(core);
        profiler.startFrame(true);
        if (unnamedFirst) profiler.begin(nullptr);
        else profiler.begin("(unnamed scope)");
        profiler.end();
        if (unnamedFirst) profiler.begin("(unnamed scope)");
        else profiler.begin(nullptr);
        profiler.end();
        profiler.finishFrame();
        REQUIRE(profiler.scopeCount() == 1); // the second is refused: the name is taken
        CHECK(std::string(profiler.scopes()[0].name) == (unnamedFirst ? "" : "(unnamed scope)"));
        CHECK(profiler.droppedScopes() == 1);
    }
}

TEST_CASE("a scope timed by someone else is in the frame like any other, with its own times, and a profiler that is off takes none")
{
    ProfilerImpl profiler;
    profiler.startFrame(true);
    profiler.recordScope("Inspect: pump", 0.0, 1.25);
    {
        LENS_PROFILE(profiler, "Own");
    }
    profiler.finishFrame();
    REQUIRE(profiler.scopeCount() == 2);
    CHECK(std::string(profiler.scopes()[0].name) == "Inspect: pump");
    CHECK(profiler.scopes()[0].durationMs == 1.25);
    CHECK(profiler.scopes()[0].depth == 0);

    profiler.startFrame(false);
    profiler.recordScope("Inspect: pump", 0.0, 1.25);
    profiler.finishFrame();
    CHECK(profiler.scopeCount() == 0);
}

TEST_CASE("scopes timed by someone else count toward the most a frame holds, and a name the core refuses is left out and counted")
{
    ProfilerImpl profiler;
    profiler.startFrame(true);
    for (size_t i = 0; i < Profiler::maxScopes + 3; ++i) profiler.recordScope("Many", 0.0, 0.1);
    profiler.recordScope("caf\xC3\xA9", 0.0, 0.1); // not printable ASCII
    profiler.finishFrame();
    CHECK(profiler.scopeCount() == Profiler::maxScopes);
    CHECK(profiler.droppedScopes() == 4);
}

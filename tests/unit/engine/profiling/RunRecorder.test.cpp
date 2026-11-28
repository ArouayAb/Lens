// Tests of RunRecorder: what is kept of a recorded run, in order, and when it keeps nothing.
#include <doctest/doctest.h>

#include <chrono>
#include <cstring>
#include <vector>
#include "engine/profiling/RunRecorder.hpp"

using namespace Lens;
using namespace Lens::Internal;
using Clock = RunRecorder::Clock;

namespace {

    FrameSample sampleOf(uint64_t frame, double milliseconds, uint32_t scopeCount)
    {
        FrameSample sample;
        sample.frame = frame;
        sample.frameMs = milliseconds;
        sample.scopeCount = scopeCount;
        return sample;
    }

    ProfileScopeRecord scope(const char* name, double startMs, double durationMs)
    {
        ProfileScopeRecord record;
        record.name = name;
        record.startMs = startMs;
        record.durationMs = durationMs;
        return record;
    }

} // namespace

TEST_CASE("a recorder that was not started keeps nothing")
{
    RunRecorder recorder;
    const std::vector<ProfileScopeRecord> scopes{scope("A", 0, 1)};
    recorder.add(sampleOf(1, 10.0, 1), Clock::now(), scopes, EngineStats{});
    CHECK_FALSE(recorder.recording());
    CHECK(recorder.frameCount() == 0);
}

TEST_CASE("frames are kept in order with their scopes and the start of each from the start of the first")
{
    RunRecorder recorder;
    recorder.start(0);
    const auto begin = Clock::now();
    const std::vector<ProfileScopeRecord> first{scope("A", 0.0, 1.0), scope("B", 1.0, 2.0)};
    const std::vector<ProfileScopeRecord> second{scope("C", 0.5, 0.25)};
    recorder.add(sampleOf(1, 10.0, 2), begin, first, EngineStats{});
    recorder.add(sampleOf(2, 12.0, 1), begin + std::chrono::milliseconds(20), second, EngineStats{});

    REQUIRE(recorder.frameCount() == 2);
    CHECK(recorder.frame(0).startMs == 0.0);
    CHECK(recorder.frame(1).startMs == doctest::Approx(20.0));
    REQUIRE(recorder.scopesOf(recorder.frame(0)).size() == 2);
    CHECK(std::strcmp(recorder.scopesOf(recorder.frame(0))[1].name, "B") == 0);
    REQUIRE(recorder.scopesOf(recorder.frame(1)).size() == 1);
    CHECK(std::strcmp(recorder.scopesOf(recorder.frame(1))[0].name, "C") == 0);
    CHECK(recorder.frame(1).sample.frame == 2);
}

TEST_CASE("the warm-up frames are skipped, and counted")
{
    RunRecorder recorder;
    recorder.start(3);
    for (uint64_t frame = 1; frame <= 5; ++frame) recorder.add(sampleOf(frame, 10.0, 0), Clock::now(), {}, EngineStats{});
    REQUIRE(recorder.frameCount() == 2);
    CHECK(recorder.frame(0).sample.frame == 4);
    CHECK(recorder.warmupSkipped() == 3);
}

TEST_CASE("the GPU's times of each frame are kept, and the largest memory use seen")
{
    RunRecorder recorder;
    recorder.start(0);

    EngineStats one;
    one.gpuPassCount = 2;
    std::strcpy(one.gpuPasses[0].name, "Frame");
    one.gpuPasses[0].milliseconds = 3.0;
    std::strcpy(one.gpuPasses[1].name, "Scene");
    one.gpuPasses[1].milliseconds = 2.0;
    one.memory.process = 500;
    one.memory.gpuUsed = 100;
    EngineStats two;
    two.memory.process = 400; // lower: the peak stays
    two.memory.gpuUsed = 300;

    recorder.add(sampleOf(1, 10.0, 0), Clock::now(), {}, one);
    recorder.add(sampleOf(2, 10.0, 0), Clock::now(), {}, two);

    REQUIRE(recorder.gpuPassesOf(recorder.frame(0)).size() == 2);
    CHECK(std::strcmp(recorder.gpuPassesOf(recorder.frame(0))[1].name, "Scene") == 0);
    CHECK(recorder.gpuPassesOf(recorder.frame(0))[1].milliseconds == 2.0);
    CHECK(recorder.gpuPassesOf(recorder.frame(1)).empty());
    CHECK(recorder.peakMemory().process == 500);
    CHECK(recorder.peakMemory().gpuUsed == 300);
}

TEST_CASE("a recording stops by itself when it is full, and a new one starts from nothing")
{
    RunRecorder recorder;
    recorder.start(0);
    for (size_t i = 0; i < Profiler::maxRecordedFrames + 5; ++i) recorder.add(sampleOf(i, 1.0, 0), Clock::now(), {}, EngineStats{});
    CHECK(recorder.frameCount() == Profiler::maxRecordedFrames);
    CHECK_FALSE(recorder.recording());

    recorder.start(0);
    CHECK(recorder.recording());
    CHECK(recorder.frameCount() == 0);
    CHECK(recorder.peakMemory().process == 0);
}

TEST_CASE("stopping keeps what was recorded")
{
    RunRecorder recorder;
    recorder.start(0);
    recorder.add(sampleOf(1, 1.0, 0), Clock::now(), {}, EngineStats{});
    recorder.stop();
    recorder.add(sampleOf(2, 1.0, 0), Clock::now(), {}, EngineStats{});
    CHECK(recorder.frameCount() == 1);
}

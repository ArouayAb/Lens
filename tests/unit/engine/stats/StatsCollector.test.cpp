// Tests of StatsCollector: collects the numbers of Engine::stats().
#include <doctest/doctest.h>

#include <cstring>
#include <string>
#include <vector>
#include "engine/stats/StatsCollector.hpp"
#include "util/diagnostics/AllocationCounter.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("frame time statistics are computed from the recent frames")
{
    StatsCollector collector;
    for (const double milliseconds : {10.0, 20.0, 30.0}) collector.addFrameTime(milliseconds);

    const FrameTimeStats& frameTime = collector.stats().frameTime;
    CHECK(frameTime.latest == doctest::Approx(30.0));
    CHECK(frameTime.average == doctest::Approx(20.0));
    CHECK(frameTime.minimum == doctest::Approx(10.0));
    CHECK(frameTime.maximum == doctest::Approx(30.0));
    CHECK(collector.stats().fps == doctest::Approx(50.0)); // 1000 / 20
}

TEST_CASE("only the last 120 frames count, and the history is oldest first")
{
    StatsCollector collector;
    for (int i = 1; i <= 200; ++i) collector.addFrameTime(static_cast<double>(i)); // 1 .. 200

    REQUIRE(collector.historyCount() == StatsCollector::historySize);
    CHECK(collector.historyAt(0) == doctest::Approx(81.0));    // 200 - 120 + 1
    CHECK(collector.historyAt(119) == doctest::Approx(200.0));
    CHECK(collector.stats().frameTime.minimum == doctest::Approx(81.0));
    CHECK(collector.stats().frameTime.maximum == doctest::Approx(200.0));
    CHECK(collector.historyAt(120) == 0.0); // past the end
}

TEST_CASE("the one percent low is the slowest frames, not the average")
{
    StatsCollector collector;
    for (int i = 0; i < 119; ++i) collector.addFrameTime(10.0);
    collector.addFrameTime(100.0); // one stutter in 120 frames

    CHECK(collector.stats().frameTime.average == doctest::Approx(10.75));
    CHECK(collector.stats().frameTime.maximum == doctest::Approx(100.0));
    // 99th percentile of 120 values is the 119th: with a single outlier that is still 10, the outlier is the 120th.
    CHECK(collector.stats().frameTime.onePercentLow == doctest::Approx(10.0));

    collector.addFrameTime(100.0); // two stutters now
    CHECK(collector.stats().frameTime.onePercentLow == doctest::Approx(100.0));
}

TEST_CASE("the statistics keep the GPU times, cut to fit")
{
    StatsCollector collector;
    std::vector<Rhi::GpuTiming> timings;
    for (int i = 0; i < 12; ++i) timings.push_back({"Pass number " + std::to_string(i), 0.5 * i});
    timings[3].name = "A name that is much longer than the room that is kept for it";
    collector.setGpuPasses(timings);

    const EngineStats& stats = collector.stats();
    CHECK(stats.gpuPassCount == static_cast<uint32_t>(maxGpuPasses)); // 8 of the 12
    CHECK(std::string(stats.gpuPasses[0].name) == "Pass number 0");
    CHECK(stats.gpuPasses[2].milliseconds == doctest::Approx(1.0));
    CHECK(std::string(stats.gpuPasses[3].name).size() == sizeof(stats.gpuPasses[3].name) - 1); // cut, and still a proper string
    CHECK(std::string(stats.gpuPasses[3].name) == "A name that is much lon"); // 23 letters and the terminator

    collector.setGpuPasses({});
    CHECK(collector.stats().gpuPassCount == 0);
}

TEST_CASE("the statistics keep the physics numbers they are given")
{
    StatsCollector collector;
    CHECK(collector.stats().physics.bodies == 0);

    PhysicsStats physics;
    physics.bodies = 7;
    physics.awakeBodies = 3;
    physics.steps = 1;
    physics.stepMs = 0.25;
    collector.setPhysics(physics);
    CHECK(collector.stats().physics.bodies == 7);
    CHECK(collector.stats().physics.awakeBodies == 3);
    CHECK(collector.stats().physics.steps == 1);
    CHECK(collector.stats().physics.stepMs == 0.25);
}

TEST_CASE("the statistics keep what each pass drew, as many as fit, and none from an earlier frame")
{
    StatsCollector collector;
    PassStats passes[3];
    std::strcpy(passes[0].name, "Shadows");
    passes[0].drawCalls = 4;
    std::strcpy(passes[1].name, "Scene");
    passes[1].drawCalls = 9;
    passes[1].triangles = 1000;
    passes[1].entitiesSeen = 12;
    passes[1].entitiesDrawn = 9;
    collector.setPasses(passes, 2);
    REQUIRE(collector.stats().passCount == 2);
    CHECK(std::string(collector.stats().passes[1].name) == "Scene");
    CHECK(collector.stats().passes[1].triangles == 1000);
    CHECK(collector.stats().passes[1].entitiesSeen == 12);
    CHECK(collector.stats().passes[1].entitiesDrawn == 9);

    collector.setPasses(passes, 1); // the next frame had fewer passes
    CHECK(collector.stats().passCount == 1);

    std::vector<PassStats> many(maxPassStats + 5);
    collector.setPasses(many.data(), many.size());
    CHECK(collector.stats().passCount == static_cast<uint32_t>(maxPassStats));
}

TEST_CASE("the statistics keep what the frame allocated, and whether this build counts")
{
    StatsCollector collector;
    CHECK_FALSE(collector.stats().allocations.counted);
    CHECK(collector.stats().allocations.allocations == 0);

    AllocationStats allocations;
    allocations.counted = true;
    allocations.allocations = 120;
    allocations.bytes = 4096;
    collector.setAllocations(allocations);
    CHECK(collector.stats().allocations.counted);
    CHECK(collector.stats().allocations.allocations == 120);
    CHECK(collector.stats().allocations.bytes == 4096);
}

#if LENS_COUNT_ALLOCATIONS
TEST_CASE("adding a frame time allocates nothing: the lows are found in room the collector keeps")
{
    StatsCollector collector;
    for (int i = 0; i < 10; ++i) collector.addFrameTime(8.0 + static_cast<double>(i));
    const AllocationTotals before = allocationTotals();
    for (int i = 0; i < 300; ++i) collector.addFrameTime(10.0 + static_cast<double>(i % 7)); // past the length of the history, which wraps
    const AllocationTotals after = allocationTotals();
    CHECK(after.allocations == before.allocations);
    CHECK(collector.stats().frameTime.minimum == 10.0);
    CHECK(collector.stats().frameTime.maximum == 16.0);
}
#endif

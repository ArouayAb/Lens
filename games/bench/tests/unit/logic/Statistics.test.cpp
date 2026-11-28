// Tests of FrameStatistics: what a scene's frames add up to.
#include <doctest/doctest.h>

#include "Statistics.hpp"

using namespace Bench;

TEST_CASE("without frames everything is 0")
{
    const FrameStatistics none;
    CHECK(none.frames() == 0);
    CHECK(none.averageFrameMs() == 0.0);
    CHECK(none.onePercentLowFps() == 0.0);
    CHECK(none.averageGpuMs() == 0.0);
    CHECK(none.averagePhysicsStepMs() == 0.0);
    CHECK(none.averageDrawCalls() == 0);
    CHECK(none.peakBodies() == 0);
}

TEST_CASE("the average frame is the total over the number of frames")
{
    FrameStatistics stats;
    for (const double ms : {10.0, 20.0, 30.0}) stats.add({ms});
    CHECK(stats.frames() == 3);
    CHECK(stats.totalMs() == doctest::Approx(60.0));
    CHECK(stats.averageFrameMs() == doctest::Approx(20.0));
}

TEST_CASE("the 1% low is the rate of the slowest hundredth of the frames: 1 of 100, the average of the 2 slowest of 200")
{
    FrameStatistics stats;
    for (int i = 0; i < 99; ++i) stats.add({10.0});
    stats.add({50.0});
    CHECK(stats.onePercentLowFps() == doctest::Approx(1000.0 / 50.0)); // 1 frame of 100
    FrameStatistics more;
    for (int i = 0; i < 198; ++i) more.add({10.0});
    more.add({40.0});
    more.add({60.0});
    CHECK(more.onePercentLowFps() == doctest::Approx(1000.0 / 50.0)); // 2 frames of 200: the average of 40 and 60
}

TEST_CASE("with fewer than a hundred frames the 1% low is the slowest one")
{
    FrameStatistics stats;
    for (const double ms : {8.0, 9.0, 25.0, 10.0}) stats.add({ms});
    CHECK(stats.onePercentLowFps() == doctest::Approx(40.0));
}

TEST_CASE("the GPU time is the average over the frames that had one, and a GPU that cannot time itself gives 0")
{
    FrameStatistics stats;
    stats.add({10.0, 4.0});
    stats.add({10.0, 0.0});
    stats.add({10.0, 8.0});
    CHECK(stats.averageGpuMs() == doctest::Approx(6.0));
    FrameStatistics blind;
    blind.add({10.0, 0.0});
    CHECK(blind.averageGpuMs() == 0.0);
}

TEST_CASE("the cost of a physics step is the time of all the steps over their number, so a frame with no step does not make steps look cheap")
{
    FrameStatistics stats;
    stats.add({16.0, 0.0, 6.0, 2}); // two steps that took 6 ms together
    stats.add({16.0, 0.0, 0.0, 0}); // too short for a step
    stats.add({16.0, 0.0, 12.0, 1});
    CHECK(stats.averagePhysicsStepMs() == doctest::Approx(18.0 / 3.0));
}

TEST_CASE("the peaks are the largest of the frames, and the draws are an average")
{
    FrameStatistics stats;
    stats.add({10.0, 0.0, 0.0, 0, 100, 1000, 5000, 1ull << 30});
    stats.add({10.0, 0.0, 0.0, 0, 400, 3000, 7000, 2ull << 30});
    stats.add({10.0, 0.0, 0.0, 0, 250, 2000, 6000, 1ull << 30});
    CHECK(stats.peakBodies() == 400);
    CHECK(stats.peakMemoryBytes() == (2ull << 30));
    CHECK(stats.averageDrawCalls() == 2000);
    CHECK(stats.averageTriangles() == 6000);
}

TEST_CASE("the memory peaks are the largest of the frames, for the program, the GPU, the textures and the meshes")
{
    FrameStatistics stats;
    FrameStatistics::Frame a{10.0};
    a.memoryBytes = 100;
    a.gpuBytes = 1000;
    a.textureBytes = 800;
    a.meshBytes = 200;
    FrameStatistics::Frame b{10.0};
    b.memoryBytes = 90;
    b.gpuBytes = 1500;
    b.textureBytes = 900;
    b.meshBytes = 150;
    stats.add(a);
    stats.add(b);
    CHECK(stats.peakMemoryBytes() == 100);
    CHECK(stats.peakGpuBytes() == 1500);
    CHECK(stats.peakTextureBytes() == 900);
    CHECK(stats.peakMeshBytes() == 200);
}


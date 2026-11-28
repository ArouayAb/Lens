// Tests of the results: the JSON and the table.
#include <doctest/doctest.h>

#include "Results.hpp"

using namespace Bench;

namespace {

    RunInfo run()
    {
        RunInfo info;
        info.gpu = "Test GPU";
        info.backend = "Vulkan";
        info.preset = "ultra";
        info.windowMode = "windowed";
        info.resolution = "1080p";
        info.pixelsWide = 1920;
        info.pixelsHigh = 1080;
        info.threads = 10;
        info.engineVersion = "0.2.0";
        info.overall = 10234.0;
        return info;
    }

    SceneResult scene(const std::string& name, double reference)
    {
        SceneResult s;
        s.name = name;
        s.metric = "frame ms";
        s.measured = 8.0;
        s.reference = reference;
        s.score = reference > 0.0 ? reference / 8.0 * 10000.0 : 0.0;
        s.frames = 600;
        s.seconds = 5.0;
        s.averageFrameMs = 8.0;
        s.onePercentLowFps = 90.0;
        s.averageGpuMs = 6.5;
        s.peakBodies = 12000;
        s.peakGpuBytes = 3000000000ull;
        s.peakTextureBytes = 2600000000ull;
        s.peakMeshBytes = 175000000ull;
        s.buildSeconds = 7.25;
        return s;
    }

} // namespace

TEST_CASE("the JSON has the run, the choices and every scene")
{
    const std::string json = toJson(run(), {scene("city", 8.0), scene("physics", 16.0)});
    for (const char* wanted : {"\"gpu\": \"Test GPU\"", "\"preset\": \"ultra\"", "\"windowMode\": \"windowed\"", "\"resolution\": \"1080p\"", "\"pixels\": [1920, 1080]", "\"threads\": 10",
                               "\"score\": 10234", "\"name\": \"city\"", "\"name\": \"physics\"", "\"peakBodies\": 12000", "\"averageGpuMs\": 6.500", "\"engineVersion\": \"0.2.0\"", "\"peakGpuBytes\": 3000000000", "\"peakTextureBytes\": 2600000000", "\"peakMeshBytes\": 175000000", "\"buildSeconds\": 7.25"}) {
        INFO(wanted);
        CHECK(json.find(wanted) != std::string::npos);
    }
    CHECK(json.front() == '{');
    CHECK(json.back() == '\n');
}

TEST_CASE("a quick run, and a scene with no reference, have no score, written as null")
{
    RunInfo quick = run();
    quick.quick = true;
    const std::string json = toJson(quick, {scene("city", 8.0)});
    CHECK(json.find("\"quick\": true") != std::string::npos);
    CHECK(json.find("\"score\": null") != std::string::npos);
    const std::string uncalibrated = toJson(run(), {scene("city", 0.0)});
    CHECK(uncalibrated.find("\"name\": \"city\", \"loadScale\": 1.00, \"metric\": \"frame ms\", \"measured\": 8.000, \"reference\": 0.000, \"score\": null") != std::string::npos);
}

TEST_CASE("text that needs it is escaped, and a run with no scenes is still JSON")
{
    RunInfo odd = run();
    odd.gpu = "Quote \" and \\ and\nnewline";
    const std::string json = toJson(odd, {});
    CHECK(json.find("Quote \\\" and \\\\ and\\nnewline") != std::string::npos);
    CHECK(json.find("\"scenes\": []") != std::string::npos);
}

TEST_CASE("the table has the machine, a row for each scene and the overall score, and a quick run says it has none")
{
    const std::string table = toTable(run(), {scene("city", 8.0), scene("physics", 16.0)});
    CHECK(table.find("Test GPU") != std::string::npos);
    CHECK(table.find("1920x1080") != std::string::npos);
    CHECK(table.find("city") != std::string::npos);
    CHECK(table.find("physics") != std::string::npos);
    CHECK(table.find("Overall score: 10234") != std::string::npos);
    RunInfo quick = run();
    quick.quick = true;
    const std::string quickTable = toTable(quick, {scene("city", 8.0)});
    CHECK(quickTable.find("QUICK RUN: no score") != std::string::npos);
    CHECK(quickTable.find("Overall score") == std::string::npos);
}

TEST_CASE("a scene run at another load than the reference shows its scale and has no score")
{
    RunInfo info;
    SceneResult scene;
    scene.name = "avalanche";
    scene.reference = 4.0;
    scene.measured = 5.0;
    scene.score = 8000.0;
    scene.loadScale = 2.0f;
    const std::string json = toJson(info, {scene});
    CHECK(json.find("\"loadScale\": 2.00") != std::string::npos);
    CHECK(json.find("\"score\": null") != std::string::npos);
    const std::string table = toTable(info, {scene});
    CHECK(table.find("avalanche x2.0") != std::string::npos);
    CHECK(table.find("8000") == std::string::npos);
    scene.loadScale = 1.0f;
    CHECK(toTable(info, {scene}).find("8000") != std::string::npos);
}

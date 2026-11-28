// Tests of ProfileExport: the three files of a saved run, written from a recording with known numbers.
#include <doctest/doctest.h>

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <string>
#include "engine/profiling/ProfileExport.hpp"
#include "util/diagnostics/AllocationCounter.hpp"
#include "data/TestResources.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;
using Clock = RunRecorder::Clock;
namespace fs = std::filesystem;

namespace {

    ProfileScopeRecord scope(const char* name, uint32_t depth, double startMs, double durationMs)
    {
        ProfileScopeRecord record;
        record.name = name;
        record.depth = depth;
        record.startMs = startMs;
        record.durationMs = durationMs;
        return record;
    }

    // Ten frames of 10 ms, except the last, which takes 40 and is a hitch. Each has the scopes "Update" (1 ms, and 3 ms in the last) and, inside it, "Think".
    RunRecorder tenFrames()
    {
        RunRecorder run;
        run.start(0);
        const auto begin = Clock::now();
        for (uint64_t i = 1; i <= 10; ++i) {
            const bool last = i == 10;
            FrameSample sample;
            sample.frame = i;
            sample.frameMs = last ? 40.0 : 10.0;
            sample.hitch = last;
            sample.stages.record = 2.0;
            sample.drawCalls = 4;
            sample.triangles = 100;
            sample.physics.bodies = static_cast<uint32_t>(i);
            sample.physics.stepMs = 0.5;
            sample.gpuMs = 1.5;
            sample.allocations = 100 + i;
            sample.allocatedBytes = 4096;
            sample.scopeCount = 2;
            ProfileScopeRecord update = scope("Update", 0, 0.0, last ? 3.0 : 1.0);
            update.allocations = 7;
            const ProfileScopeRecord scopes[] = {update, scope("Think \"hard\"", 1, 0.5, 0.25)};
            EngineStats stats;
            stats.gpuPassCount = 2;
            std::strcpy(stats.gpuPasses[0].name, "Frame");
            stats.gpuPasses[0].milliseconds = 1.5;
            std::strcpy(stats.gpuPasses[1].name, "Scene");
            stats.gpuPasses[1].milliseconds = 1.0;
            stats.memory.process = 1000 * i;
            run.add(sample, begin + std::chrono::milliseconds(10 * (i - 1)), scopes, stats);
        }
        return run;
    }

    ProfileRunInfo someInfo()
    {
        ProfileRunInfo info;
        info.engineVersion = "9.8.7";
        info.backend = "null";
        info.gpu = "Test GPU";
        info.settings.graphics.msaa = 4;
        return info;
    }

} // namespace

TEST_CASE("the frames file has a header and one row for each frame, with the numbers in the columns of the header")
{
    const RunRecorder run = tenFrames();
    std::ostringstream out;
    writeFramesCsv(run, out);

    std::istringstream lines(out.str());
    std::string header, first, line, last;
    std::getline(lines, header);
    std::getline(lines, first);
    int rows = 1;
    while (std::getline(lines, line)) {
        last = line;
        ++rows;
    }
    CHECK(rows == 10);
    CHECK(header.rfind("frame,startMs,frameMs,", 0) == 0);
    CHECK(header.find(",allocations,allocatedBytes,scopes,hitch") != std::string::npos);
    CHECK(first == "1,0.0000,10.0000,0.0000,0.0000,0.0000,2.0000,0.0000,1.5000,4,100,1,0,0,0.5000,101,4096,2,0");
    CHECK(last.rfind("10,90.0000,40.0000,", 0) == 0);
    CHECK(last.back() == '1'); // the hitch flag
    // As many columns in every row as in the header.
    const auto columns = [](const std::string& text) { return std::count(text.begin(), text.end(), ',') + 1; };
    CHECK(columns(first) == columns(header));
    CHECK(columns(last) == columns(header));
}

TEST_CASE("the trace holds a frame event with the scopes of the frame inside it, and the GPU's times on a track of their own")
{
    const RunRecorder run = tenFrames();
    std::ostringstream out;
    writeChromeTrace(run, out);

    const nlohmann::json trace = nlohmann::json::parse(out.str()); // it is valid JSON, quotes in names included
    const nlohmann::json& events = trace["traceEvents"];
    REQUIRE(events.is_array());

    int frames = 0, updates = 0, thinks = 0, gpuFrame = 0, gpuScene = 0, metadata = 0;
    for (const nlohmann::json& event : events) {
        const std::string phase = event["ph"];
        if (phase == "M") {
            ++metadata;
            continue;
        }
        CHECK(phase == "X");
        const std::string name = event["name"];
        const int track = event["tid"];
        if (name.rfind("Frame ", 0) == 0 && track == 1) ++frames;
        if (name == "Update") ++updates;
        if (name == "Think \"hard\"") ++thinks;
        if (name == "Frame" && track == 2) ++gpuFrame;
        if (name == "Scene" && track == 2) ++gpuScene;
    }
    CHECK(metadata == 3);
    CHECK(frames == 10);
    CHECK(updates == 10);
    CHECK(thinks == 10);
    CHECK(gpuFrame == 10);
    CHECK(gpuScene == 10);

    // A scope that allocated says how often, in the arguments of its event; one that did not has none.
    int withAllocations = 0, withoutArguments = 0;
    for (const nlohmann::json& event : events) {
        if (event["ph"] != "X") continue;
        if (event["name"] == "Update") {
            REQUIRE(event.contains("args"));
            CHECK(event["args"]["allocations"] == 7);
            ++withAllocations;
        }
        if (event["name"] == "Think \"hard\"" && !event.contains("args")) ++withoutArguments;
    }
    CHECK(withAllocations == 10);
    CHECK(withoutArguments == 10);

    // The times are in microseconds, and a scope starts inside its frame: frame 2 begins at 10 ms, and its scope "Think" 0.5 ms after that.
    for (const nlohmann::json& event : events) {
        if (event["ph"] == "X" && event["name"] == "Frame 2") {
            CHECK(event["ts"].get<double>() == doctest::Approx(10000.0));
            CHECK(event["dur"].get<double>() == doctest::Approx(10000.0));
            CHECK(event["args"]["hitch"] == false);
        }
        if (event["ph"] == "X" && event["name"] == "Frame 10") CHECK(event["args"]["hitch"] == true);
    }
}

TEST_CASE("names are escaped, so any name gives valid JSON")
{
    RunRecorder run;
    run.start(0);
    FrameSample sample;
    sample.frame = 1;
    sample.frameMs = 1.0;
    sample.scopeCount = 1;
    const ProfileScopeRecord scopes[] = {scope("back\\slash \"quote\" tab\t line\nbreak \x01 control", 0, 0.0, 0.5)};
    run.add(sample, Clock::now(), scopes, EngineStats{});

    std::ostringstream out;
    writeChromeTrace(run, out);
    const nlohmann::json trace = nlohmann::json::parse(out.str());
    bool found = false;
    for (const nlohmann::json& event : trace["traceEvents"]) {
        if (event["ph"] == "X" && event["name"] == std::string("back\\slash \"quote\" tab\t line\nbreak \x01 control")) found = true;
    }
    CHECK(found);
}

TEST_CASE("the summary has the run, the frame times, the lows, the worst frame, the stages, physics, memory and every scope")
{
    const RunRecorder run = tenFrames();
    const nlohmann::json summary = makeSummary(run, someInfo());

    CHECK(summary["engine"] == "9.8.7");
    CHECK(summary["backend"] == "null");
    CHECK(summary["gpu"] == "Test GPU");
    CHECK(summary["settings"]["graphics"]["msaa"] == 4);
    CHECK(summary["frames"] == 10);
    CHECK(summary["warmupFramesSkipped"] == 0);
    CHECK(summary["durationSeconds"].get<double>() == doctest::Approx(0.13));

    const nlohmann::json& frameMs = summary["frameMs"];
    CHECK(frameMs["average"].get<double>() == doctest::Approx(13.0)); // nine of 10 ms and one of 40
    CHECK(frameMs["median"].get<double>() == doctest::Approx(10.0));
    CHECK(frameMs["minimum"].get<double>() == doctest::Approx(10.0));
    CHECK(frameMs["maximum"].get<double>() == doctest::Approx(40.0));
    CHECK(frameMs["onePercentLow"].get<double>() == doctest::Approx(40.0)); // with 10 frames, the slowest 1% is the worst one
    CHECK(frameMs["pointOnePercentLow"].get<double>() == doctest::Approx(40.0));
    CHECK(summary["fps"]["average"].get<double>() == doctest::Approx(1000.0 / 13.0));
    CHECK(summary["fps"]["onePercentLow"].get<double>() == doctest::Approx(25.0));
    CHECK(summary["worstFrame"]["frame"] == 10);
    CHECK(summary["worstFrame"]["frameMs"].get<double>() == doctest::Approx(40.0));
    CHECK(summary["hitches"] == 1);

    CHECK(summary["stagesMs"]["record"].get<double>() == doctest::Approx(2.0));
    CHECK(summary["gpuMs"].get<double>() == doctest::Approx(1.5));
    CHECK(summary["drawCalls"].get<double>() == doctest::Approx(4.0));
    CHECK(summary["physics"]["bodiesMax"] == 10);
    CHECK(summary["physics"]["stepMsAverage"].get<double>() == doctest::Approx(0.5));
    CHECK(summary["peakMemoryBytes"]["process"] == 10000);

    // The allocations of the run: per frame and for each scope. (Whether this build counts them is the build's, so that is what the summary says.)
    CHECK(summary["allocations"]["counted"] == allocationsAreCounted());
    CHECK(summary["allocations"]["perFrame"].get<double>() == doctest::Approx(105.5)); // 101 to 110
    CHECK(summary["allocations"]["bytesPerFrame"].get<double>() == doctest::Approx(4096.0));
    CHECK(summary["allocations"]["maxPerFrame"] == 110);

    // "Update" cost 9 x 1 ms + 3 ms; "Think" 10 x 0.25 ms. The one that costs most is first.
    const nlohmann::json& scopes = summary["scopes"];
    REQUIRE(scopes.size() == 2);
    CHECK(scopes[0]["name"] == "Update");
    CHECK(scopes[0]["count"] == 10);
    CHECK(scopes[0]["totalMs"].get<double>() == doctest::Approx(12.0));
    CHECK(scopes[0]["averageMsPerFrame"].get<double>() == doctest::Approx(1.2));
    CHECK(scopes[0]["maxMs"].get<double>() == doctest::Approx(3.0));
    CHECK(scopes[0]["allocations"] == 70);                                        // 7 in each of the 10 frames
    CHECK(scopes[0]["allocationsPerFrame"].get<double>() == doctest::Approx(7.0));
    CHECK(scopes[1]["allocations"] == 0);
    CHECK(scopes[1]["name"] == "Think \"hard\"");
    CHECK(scopes[1]["totalMs"].get<double>() == doctest::Approx(2.5));
}

TEST_CASE("the lows follow the same rank rule as the statistics: the 1% low of 200 frames is the second slowest")
{
    RunRecorder run;
    run.start(0);
    for (uint64_t i = 1; i <= 200; ++i) {
        FrameSample sample;
        sample.frame = i;
        sample.frameMs = static_cast<double>(i); // 1 ms, 2 ms ... 200 ms
        run.add(sample, Clock::now(), {}, EngineStats{});
    }
    const nlohmann::json summary = makeSummary(run, someInfo());
    CHECK(summary["frameMs"]["onePercentLow"].get<double>() == doctest::Approx(198.0)); // ceil(0.99 * 200) = 198th of 200
    CHECK(summary["frameMs"]["pointOnePercentLow"].get<double>() == doctest::Approx(200.0));
    CHECK(summary["frameMs"]["median"].get<double>() == doctest::Approx(100.0));
}

TEST_CASE("a summary of a recording with no frame is refused, and says why")
{
    RunRecorder run;
    run.start(0);
    CHECK_THROWS_WITH_AS(static_cast<void>(makeSummary(run, someInfo())), doctest::Contains("nothing was recorded"), std::runtime_error);
}

TEST_CASE("saving writes the three files into a folder that it makes")
{
    const RunRecorder run = tenFrames();
    const fs::path folder = fs::temp_directory_path() / uniqueName("lens_profile") / "nested";
    saveProfile(run, someInfo(), folder);

    for (const char* name : {"frames.csv", "trace.json", "summary.json"}) {
        INFO(name);
        CHECK(fs::exists(folder / name));
        CHECK(fs::file_size(folder / name) > 0);
    }
    std::ifstream summaryFile(folder / "summary.json");
    const nlohmann::json summary = nlohmann::json::parse(summaryFile);
    CHECK(summary["frames"] == 10);
    fs::remove_all(folder.parent_path());
}

TEST_CASE("saving an empty recording makes no folder, and a folder that cannot be made is explained")
{
    RunRecorder empty;
    empty.start(0);
    const fs::path folder = fs::temp_directory_path() / uniqueName("lens_profile_empty");
    CHECK_THROWS_AS(saveProfile(empty, someInfo(), folder), std::runtime_error);
    CHECK_FALSE(fs::exists(folder));

    const fs::path file = writeTempFile("lens_profile_not_a_folder.txt", "x"); // a folder cannot be made inside a file
    CHECK_THROWS_WITH_AS(saveProfile(tenFrames(), someInfo(), file / "inside"), doctest::Contains("cannot be made"), std::runtime_error);
    fs::remove(file);
}

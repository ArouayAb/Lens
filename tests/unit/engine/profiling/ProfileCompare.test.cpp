// Tests of ProfileCompare: what two saved runs say about each other, and the command line of the tool that prints it.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>
#include "engine/profiling/ProfileCompare.hpp"
#include "data/TestResources.hpp"

using namespace Lens::Internal;
using namespace LensTest;
using Json = nlohmann::json;
namespace fs = std::filesystem;

namespace {

    // A summary like Profiler::save writes, with a frame time and a scope that can be changed.
    Json summary(double average, double scopeMs = 2.0, const char* gpu = "GPU A", int msaa = 4)
    {
        Json s;
        s["engine"] = "0.2.0";
        s["backend"] = "vulkan";
        s["gpu"] = gpu;
        s["settings"] = {{"graphics", {{"msaa", msaa}, {"vsync", "off"}}}, {"developer", {{"profiler", true}, {"overlay", false}}}};
        s["frames"] = 600;
        s["frameMs"] = {{"average", average}, {"median", average}, {"onePercentLow", average * 1.5}, {"pointOnePercentLow", average * 2.0}, {"maximum", average * 3.0}};
        s["stagesMs"] = {{"events", 0.01}, {"entities", 1.0}, {"acquire", 0.0}, {"record", scopeMs}, {"present", 0.5}};
        s["gpuMs"] = 4.0;
        s["drawCalls"] = 1000;
        s["triangles"] = 12000;
        s["physics"] = {{"stepMsAverage", 0.5}, {"stepMsMax", 2.0}};
        s["peakMemoryBytes"] = {{"gpuUsed", 100 * 1024 * 1024}, {"process", 200 * 1024 * 1024}};
        s["allocations"] = {{"counted", true}, {"perFrame", 100.0}, {"bytesPerFrame", 4096.0}, {"maxPerFrame", 200}};
        s["scopes"] = Json::array({{{"name", "Record scene"}, {"averageMsPerFrame", scopeMs}}, {{"name", "Update"}, {"averageMsPerFrame", 1.0}}});
        return s;
    }

    const CompareRow* row(const Comparison& comparison, const std::string& metric)
    {
        for (const CompareRow& r : comparison.rows) {
            if (r.metric == metric) return &r;
        }
        return nullptr;
    }

    bool anyNoteHas(const Comparison& comparison, const std::string& part)
    {
        for (const std::string& note : comparison.notes) {
            if (note.find(part) != std::string::npos) return true;
        }
        return false;
    }

} // namespace

TEST_CASE("the same run compared with itself has no change and passes")
{
    const Comparison comparison = compareSummaries(summary(10.0), summary(10.0), {});
    CHECK_FALSE(comparison.regressed);
    CHECK_FALSE(comparison.setupDiffers);
    CHECK(comparison.notes.empty());
    REQUIRE(row(comparison, "frameMs.average") != nullptr);
    CHECK(row(comparison, "frameMs.average")->changePercent == 0.0);
    CHECK(row(comparison, "frameMs.average")->gated);
}

TEST_CASE("a gated number that rose by more than the limit fails, and one within it does not")
{
    CHECK_FALSE(compareSummaries(summary(10.0), summary(10.9), {}).regressed); // +9%, the limit is 10%
    const Comparison slower = compareSummaries(summary(10.0), summary(12.0), {});
    CHECK(slower.regressed);
    CHECK(row(slower, "frameMs.average")->regressed);
    CHECK(row(slower, "frameMs.average")->changePercent == doctest::Approx(20.0));
    CHECK(row(slower, "frameMs.median")->regressed);        // gated by default too
    CHECK_FALSE(row(slower, "frameMs.onePercentLow")->gated); // the 1% low is not: it does not repeat from run to run

    CompareOptions strict;
    strict.maxRegressPercent = 5.0;
    CHECK(compareSummaries(summary(10.0), summary(10.9), strict).regressed);
}

TEST_CASE("getting faster never fails")
{
    const Comparison faster = compareSummaries(summary(10.0), summary(5.0), {});
    CHECK_FALSE(faster.regressed);
    CHECK(row(faster, "frameMs.average")->changePercent == doctest::Approx(-50.0));
}

TEST_CASE("only the gated numbers can fail: a slower scope is shown, and does not fail the run")
{
    const Comparison comparison = compareSummaries(summary(10.0, 2.0), summary(10.0, 4.0), {});
    CHECK_FALSE(comparison.regressed);
    REQUIRE(row(comparison, "scope: Record scene") != nullptr);
    CHECK(row(comparison, "scope: Record scene")->changePercent == doctest::Approx(100.0));
    CHECK_FALSE(row(comparison, "scope: Record scene")->gated);
    CHECK(row(comparison, "stagesMs.record")->changePercent == doctest::Approx(100.0));

    CompareOptions options;
    options.gate = {"stagesMs.record"};
    const Comparison gated = compareSummaries(summary(10.0, 2.0), summary(10.0, 4.0), options);
    CHECK(gated.regressed);
    CHECK(row(gated, "stagesMs.record")->regressed);
    CHECK_FALSE(row(gated, "frameMs.average")->gated); // the default gate is replaced, not added to
}

TEST_CASE("a time that moved by less than the noise floor is not a regression, however big its share")
{
    // 0.02 ms to 0.04 ms is +100%, and nothing.
    CHECK_FALSE(compareSummaries(summary(0.02), summary(0.04), {}).regressed);
    CompareOptions exact;
    exact.minChangeMs = 0.0;
    CHECK(compareSummaries(summary(0.02), summary(0.04), exact).regressed);
}

TEST_CASE("an unknown name to gate is refused, with the way to find the right one")
{
    CompareOptions options;
    options.gate = {"frameMs.avrage"};
    CHECK_THROWS_WITH_AS(static_cast<void>(compareSummaries(summary(1.0), summary(1.0), options)), doctest::Contains("frameMs.avrage"), std::invalid_argument);
}

TEST_CASE("the scopes listed are the ones that cost most in either run, and a scope in only one of them is new or gone")
{
    Json before = summary(10.0);
    Json after = summary(10.0);
    after["scopes"].push_back({{"name", "Shiny new scope"}, {"averageMsPerFrame", 9.0}});
    after["scopes"].push_back({{"name", "Tiny"}, {"averageMsPerFrame", 0.001}});
    CompareOptions options;
    options.scopes = 2;
    const Comparison comparison = compareSummaries(before, after, options);

    CHECK(row(comparison, "scope: Shiny new scope") != nullptr);
    CHECK(row(comparison, "scope: Record scene") != nullptr);
    CHECK(row(comparison, "scope: Update") == nullptr); // the third is left out
    CHECK(row(comparison, "scope: Tiny") == nullptr);
    CHECK(row(comparison, "scope: Shiny new scope")->baseline == 0.0);
    const std::string text = formatComparison(comparison, options);
    CHECK(text.find("new") != std::string::npos);
}

TEST_CASE("a number that one of the runs does not have is left out, not failed")
{
    Json before = summary(10.0);
    before.erase("gpuMs");
    const Comparison comparison = compareSummaries(before, summary(10.0), {});
    CHECK(row(comparison, "gpuMs") == nullptr);
    CHECK(row(comparison, "frameMs.average") != nullptr);
}

TEST_CASE("another GPU, another setting, another version and another length are said, and the developer settings are not")
{
    Json before = summary(10.0, 2.0, "GPU A", 4);
    Json after = summary(10.0, 2.0, "GPU B", 8);
    after["engine"] = "0.3.0";
    after["frames"] = 300;
    after["settings"]["developer"]["overlay"] = true; // what the developer tools show is not what is measured
    const Comparison comparison = compareSummaries(before, after, {});

    CHECK(comparison.setupDiffers);
    CHECK(anyNoteHas(comparison, "gpu differs: GPU A / GPU B"));
    CHECK(anyNoteHas(comparison, "setting graphics.msaa differs: 4 / 8"));
    CHECK(anyNoteHas(comparison, "engine version differs: 0.2.0 / 0.3.0"));
    CHECK(anyNoteHas(comparison, "different lengths: 600 and 300"));
    CHECK_FALSE(anyNoteHas(comparison, "developer"));
}

TEST_CASE("the table has a row for each number, marks the failed one, and ends by saying whether the run passed")
{
    CompareOptions options;
    const Comparison failed = compareSummaries(summary(10.0), summary(13.0), options);
    const std::string text = formatComparison(failed, options);
    CHECK(text.find("metric") == 0);
    CHECK(text.find("frameMs.average") != std::string::npos);
    CHECK(text.find("+30.0%") != std::string::npos);
    CHECK(text.find("REGRESSED") != std::string::npos);
    CHECK(text.find("FAILED: a gated number rose by more than 10.0%") != std::string::npos);

    const Comparison passed = compareSummaries(summary(10.0), summary(10.0), options);
    const std::string good = formatComparison(passed, options);
    CHECK(good.find("REGRESSED") == std::string::npos);
    CHECK(good.find("ok: no gated number rose by more than 10.0%") != std::string::npos);
}

TEST_CASE("a summary is read from its file or from the folder that holds it, and a wrong file is explained")
{
    const fs::path folder = fs::temp_directory_path() / uniqueName("lens_compare_read");
    fs::create_directories(folder);
    std::ofstream(folder / "summary.json") << summary(7.0).dump();

    CHECK(readSummary(folder)["frameMs"]["average"] == 7.0);
    CHECK(readSummary(folder / "summary.json")["frameMs"]["average"] == 7.0);
    CHECK_THROWS_WITH_AS(static_cast<void>(readSummary(folder / "missing.json")), doctest::Contains("cannot be opened"), std::runtime_error);

    std::ofstream(folder / "broken.json") << "{ not json";
    CHECK_THROWS_WITH_AS(static_cast<void>(readSummary(folder / "broken.json")), doctest::Contains("not valid JSON"), std::runtime_error);
    std::ofstream(folder / "other.json") << R"({ "something": "else" })";
    CHECK_THROWS_WITH_AS(static_cast<void>(readSummary(folder / "other.json")), doctest::Contains("not a profile summary"), std::runtime_error);
    fs::remove_all(folder);
}

TEST_CASE("the command line takes two runs and the options, with a value after a space or an equals sign")
{
    const CompareArguments parsed = parseCompareArguments({"before", "--max-regress", "5", "after", "--min-change-ms=0.1", "--gate", "gpuMs,frameMs.median", "--scopes", "3", "--strict-setup"});
    CHECK(parsed.baseline == "before");
    CHECK(parsed.current == "after");
    CHECK(parsed.options.maxRegressPercent == 5.0);
    CHECK(parsed.options.minChangeMs == doctest::Approx(0.1));
    CHECK(parsed.options.gate == std::vector<std::string>{"gpuMs", "frameMs.median"});
    CHECK(parsed.options.scopes == 3);
    CHECK(parsed.options.strictSetup);

    const CompareArguments defaults = parseCompareArguments({"a", "b"});
    CHECK(defaults.options.maxRegressPercent == 10.0);
    CHECK_FALSE(defaults.options.strictSetup);
    CHECK(defaults.options.gate.size() == 2);
    CHECK(parseCompareArguments({"--help"}).help);
}

TEST_CASE("wrong command lines are refused, naming what is wrong")
{
    CHECK_THROWS_WITH_AS(static_cast<void>(parseCompareArguments({"only-one"})), doctest::Contains("two runs"), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(parseCompareArguments({"a", "b", "c"})), std::invalid_argument);
    CHECK_THROWS_WITH_AS(static_cast<void>(parseCompareArguments({"a", "b", "--nope"})), doctest::Contains("--nope"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(static_cast<void>(parseCompareArguments({"a", "b", "--max-regress"})), doctest::Contains("needs a value"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(static_cast<void>(parseCompareArguments({"a", "b", "--max-regress", "lots"})), doctest::Contains("needs a number"), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(parseCompareArguments({"a", "b", "--max-regress", "-1"})), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(parseCompareArguments({"a", "b", "--scopes", "1.5"})), std::invalid_argument);
    CHECK_THROWS_AS(static_cast<void>(parseCompareArguments({"a", "b", "--min-change-ms", "-1"})), std::invalid_argument);
}

TEST_CASE("the usage says what the exit codes mean")
{
    const std::string usage = compareUsage();
    for (const char* part : {"--max-regress", "--gate", "--strict-setup", "Exit code"}) CHECK(usage.find(part) != std::string::npos);
}

TEST_CASE("allocations are compared when both runs counted them, and shown as worse when there are more")
{
    Json before = summary(10.0);
    Json after = summary(10.0);
    after["allocations"]["perFrame"] = 250.0;
    const Comparison comparison = compareSummaries(before, after, {});
    REQUIRE(row(comparison, "allocations.perFrame") != nullptr);
    CHECK(row(comparison, "allocations.perFrame")->changePercent == doctest::Approx(150.0));
    CHECK_FALSE(row(comparison, "allocations.perFrame")->regressed); // not gated by default
    CHECK(row(comparison, "allocations.bytesPerFrame") != nullptr);

    CompareOptions options;
    options.gate = {"allocations.perFrame"};
    CHECK(compareSummaries(before, after, options).regressed); // but it can be
}

TEST_CASE("allocations of a run made by a build that does not count are left out: they would all be 0")
{
    Json counted = summary(10.0);
    Json notCounted = summary(10.0);
    notCounted["allocations"] = {{"counted", false}, {"perFrame", 0.0}, {"bytesPerFrame", 0.0}, {"maxPerFrame", 0}};
    CHECK(row(compareSummaries(counted, notCounted, {}), "allocations.perFrame") == nullptr);
    CHECK(row(compareSummaries(notCounted, counted, {}), "allocations.perFrame") == nullptr);

    Json old = summary(10.0);
    old.erase("allocations"); // a summary from before they existed
    CHECK(row(compareSummaries(old, counted, {}), "allocations.perFrame") == nullptr);
}

TEST_CASE("the GPU is the control: the same drawing taking a very different GPU time says the machine was in another state")
{
    Json before = summary(10.0);
    Json after = summary(10.0);
    after["gpuMs"] = 6.0; // 4.0 before, for exactly the same draw calls and triangles
    const Comparison comparison = compareSummaries(before, after, {});
    CHECK(comparison.machineDiffers);
    CHECK_FALSE(comparison.setupDiffers);
    CHECK(anyNoteHas(comparison, "the GPU did the same work (1000 draw calls, 12000 triangles) but its time changed by +50%"));
    CHECK(anyNoteHas(comparison, "not comparable"));
    CHECK(formatComparison(comparison, {}).find("this result may not be a real change") != std::string::npos);
    CHECK(formatComparison(compareSummaries(before, summary(10.0), {}), {}).find("may not be a real change") == std::string::npos);

    CHECK_FALSE(compareSummaries(before, summary(10.0), {}).machineDiffers); // the same GPU time: nothing to say
    Json slightly = summary(10.0);
    slightly["gpuMs"] = 4.2; // +5%, within the limit
    CHECK_FALSE(compareSummaries(before, slightly, {}).machineDiffers);
    Json tiny = summary(10.0);
    tiny["gpuMs"] = 0.02;
    Json tinyAfter = summary(10.0);
    tinyAfter["gpuMs"] = 0.04; // +100% of nothing: under the noise floor
    tiny["gpuMs"] = 0.02;
    CHECK_FALSE(compareSummaries(tiny, tinyAfter, {}).machineDiffers);
}

TEST_CASE("a different GPU time is expected when the drawing is different, and a run without a GPU time says nothing")
{
    Json before = summary(10.0);
    Json moreWork = summary(10.0);
    moreWork["gpuMs"] = 8.0;
    moreWork["drawCalls"] = 2000; // twice the draw calls: twice the time is to be expected
    CHECK_FALSE(compareSummaries(before, moreWork, {}).machineDiffers);

    Json noGpu = summary(10.0);
    noGpu.erase("gpuMs");
    CHECK_FALSE(compareSummaries(before, noGpu, {}).machineDiffers);
}

// Tests of OverheadResults: the history file (written and read back, absent, damaged, too big) and the gate against the latest earlier result.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include "engine/overhead/OverheadResults.hpp"

using namespace Lens::Internal;

namespace {

    OverheadRecord record(const char* mode, double mean, double noise, const char* date = "2026-11-28")
    {
        return {"telemetry-off", mode, date, "Darwin arm64", mean, mean - 0.01, mean + 0.01, noise, 60};
    }

    std::filesystem::path scratch(const char* name)
    {
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / "lens_overhead_results_test";
        std::filesystem::create_directories(folder);
        return folder / name;
    }

    void write(const std::filesystem::path& path, const std::string& text)
    {
        std::ofstream(path) << text;
    }

} // namespace

TEST_CASE("results are written with their date and machine and read back as they were")
{
    const auto path = scratch("roundtrip.json");
    writeOverheadResults(path, {record("off", 0.002, 0.001), record("restored", 0.0, 0.001, "2026-12-01")});
    const auto back = readOverheadResults(path);
    REQUIRE(back.size() == 2);
    CHECK(back[0].scenario == "telemetry-off");
    CHECK(back[0].machine == "Darwin arm64");
    CHECK(back[0].meanMs == 0.002);
    CHECK(back[1].date == "2026-12-01");
    CHECK(back[1].pairs == 60);
}

TEST_CASE("a file that is not there is an empty history")
{
    CHECK(readOverheadResults(scratch("absent.json")).empty());
}

TEST_CASE("a damaged file is an error that names the file")
{
    const auto notJson = scratch("not_json.json");
    write(notJson, "{ nope");
    CHECK_THROWS_WITH_AS(static_cast<void>(readOverheadResults(notJson)), doctest::Contains("not_json.json"), std::runtime_error);
    const auto noList = scratch("no_list.json");
    write(noList, "{\"other\": 1}");
    CHECK_THROWS_WITH_AS(static_cast<void>(readOverheadResults(noList)), doctest::Contains("no \"results\" list"), std::runtime_error);
    const auto missingField = scratch("missing_field.json");
    write(missingField, "{\"results\": [{\"scenario\": \"x\"}]}");
    CHECK_THROWS_WITH_AS(static_cast<void>(readOverheadResults(missingField)), doctest::Contains("missing or wrong field"), std::runtime_error);
    const auto notObject = scratch("not_object.json");
    write(notObject, "{\"results\": [3]}");
    CHECK_THROWS_WITH_AS(static_cast<void>(readOverheadResults(notObject)), doctest::Contains("not an object"), std::runtime_error);
    const auto wrongType = scratch("wrong_type.json");
    write(wrongType, "{\"results\": [{\"scenario\": 1, \"mode\": \"a\", \"date\": \"d\", \"machine\": \"m\", \"meanMs\": 0, \"lowMs\": 0, \"highMs\": 0, \"noiseMs\": 0, \"pairs\": 1}]}");
    CHECK_THROWS_AS(static_cast<void>(readOverheadResults(wrongType)), std::runtime_error);
}

TEST_CASE("a file over the size limit is refused before it is read")
{
    const auto path = scratch("big.json");
    std::ofstream out(path);
    out << "{\"results\": [], \"pad\": \"" << std::string(maxOverheadFileBytes, 'x') << "\"}";
    out.close();
    CHECK_THROWS_WITH_AS(static_cast<void>(readOverheadResults(path)), doctest::Contains("larger than"), std::runtime_error);
}

TEST_CASE("a list over the record limit is refused")
{
    const auto path = scratch("many.json");
    CHECK_THROWS_AS(writeOverheadResults(path, std::vector<OverheadRecord>(maxOverheadRecords + 1, record("off", 0, 0))), std::invalid_argument);
}

TEST_CASE("the latest earlier result of a scenario and mode is found, and none gives null")
{
    const std::vector<OverheadRecord> history{record("off", 0.1, 0.01, "2026-11-01"), record("armed", 0.5, 0.01), record("off", 0.2, 0.01, "2026-11-20")};
    REQUIRE(latestResult(history, "telemetry-off", "off") != nullptr);
    CHECK(latestResult(history, "telemetry-off", "off")->date == "2026-11-20");
    CHECK(latestResult(history, "telemetry-off", "watch") == nullptr);
    CHECK(latestResult(history, "other", "off") == nullptr);
}

TEST_CASE("the gate passes the first result, passes a change inside the noise and fails a rise beyond it")
{
    const std::vector<OverheadRecord> history{record("off", 0.100, 0.010)};
    CHECK_FALSE(gateAgainstHistory(record("off", 0.1, 0.01), {}).hadHistory);
    CHECK_FALSE(gateAgainstHistory(record("off", 0.1, 0.01), {}).regressed);
    const GateResult inside = gateAgainstHistory(record("off", 0.105, 0.010), history);
    CHECK(inside.hadHistory);
    CHECK_FALSE(inside.regressed);
    const GateResult beyond = gateAgainstHistory(record("off", 0.200, 0.010), history);
    CHECK(beyond.regressed);
    CHECK(beyond.text.find("REGRESSED") != std::string::npos);
    const std::vector<OverheadRecord> quiet{record("off", 0.0000160, 0.0000120)};
    CHECK_FALSE(gateAgainstHistory(record("off", 0.0000290, 0.0000120), quiet).regressed); // a rise of 13 ns is below what the method can tell
    CHECK(gateAgainstHistory(record("off", 0.0030, 0.0000120), quiet).regressed);          // 3 us is not
    CHECK_FALSE(gateAgainstHistory(record("armed", 9.0, 0.010), history).hadHistory); // another mode has no history here
}

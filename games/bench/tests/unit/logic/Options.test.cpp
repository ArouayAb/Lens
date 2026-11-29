// Tests of the benchmark's options: what the command line can choose, and what it says when it is wrong.
#include <doctest/doctest.h>

#include "Options.hpp"

using namespace Bench;

namespace {

    // Reads one option from words, as the engine hands them over: the option and then everything after it.
    size_t read(Options& options, std::vector<const char*> words, std::string* error = nullptr)
    {
        std::string message;
        const size_t taken = parseOption(options, words.data(), words.size(), message);
        if (error != nullptr) *error = message;
        return taken;
    }

} // namespace

TEST_CASE("the defaults are the reference run: 1080p, windowed, ultra, every scene")
{
    const Options options;
    CHECK(std::string(options.resolution.name) == "1080p");
    CHECK(options.resolution.width == 1920);
    CHECK(options.window == WindowChoice::Windowed);
    CHECK(options.preset == Preset::Ultra);
    CHECK(options.scenes.empty());
    CHECK_FALSE(options.quick);
    CHECK(options.seed == 1);
}

TEST_CASE("the four resolutions are 720p, 1080p, 1440p and 4k, and are found by name in any case or by size")
{
    CHECK(resolutions[0].width == 1280);
    CHECK(resolutions[1].height == 1080);
    CHECK(resolutions[2].width == 2560);
    CHECK(resolutions[3].width == 3840);
    CHECK(resolutions[3].height == 2160);
    CHECK(resolutions[3].pixels() == 3840LL * 2160LL);
    REQUIRE(findResolution("4K") != nullptr);
    CHECK(findResolution("4K")->width == 3840);
    CHECK(findResolution("uhd") == findResolution("4k"));
    REQUIRE(findResolution("1280x720") != nullptr);
    CHECK(std::string(findResolution("1280x720")->name) == "720p");
    CHECK(findResolution("1000x1000") == nullptr);
    CHECK(findResolution("") == nullptr);
}

TEST_CASE("each option sets its choice and takes two words")
{
    Options options;
    CHECK(read(options, {"--resolution", "1440p"}) == 2);
    CHECK(std::string(options.resolution.name) == "1440p");
    CHECK(read(options, {"--window", "Borderless"}) == 2);
    CHECK(options.window == WindowChoice::Borderless);
    CHECK(read(options, {"--window", "fullscreen"}) == 2);
    CHECK(options.window == WindowChoice::Fullscreen);
    CHECK(read(options, {"--preset", "low"}) == 2);
    CHECK(options.preset == Preset::Low);
    CHECK(read(options, {"--preset", "HIGH"}) == 2);
    CHECK(options.preset == Preset::High);
    CHECK(read(options, {"--seconds", "7.5"}) == 2);
    CHECK(options.seconds == doctest::Approx(7.5));
    CHECK(read(options, {"--seed", "42"}) == 2);
    CHECK(options.seed == 42);
    CHECK(read(options, {"--results", "out.json"}) == 2);
    CHECK(options.resultsFile == "out.json");
    CHECK(read(options, {"--profile-dir", "runs/x"}) == 2);
    CHECK(options.profileDirectory == "runs/x");
    CHECK(read(options, {"--assets", "/data/assets"}) == 2);
    CHECK(options.assetDirectory == "/data/assets");
}

TEST_CASE("--quick takes one word, and --scene takes a list or all")
{
    Options options;
    CHECK(read(options, {"--quick", "--preset", "low"}) == 1);
    CHECK(options.quick);
    CHECK(read(options, {"--scene", "physics,City, queries"}) == 2);
    REQUIRE(options.scenes.size() == 3);
    CHECK(options.scenes[0] == "physics");
    CHECK(options.scenes[1] == "city"); // names are lower case
    CHECK(options.scenes[2] == " queries"); // a space is part of a name: the scene is not found later, with the names to choose from
    CHECK(read(options, {"--scene", "all"}) == 2);
    CHECK(options.scenes.empty());
}

TEST_CASE("an option that is not the benchmark's is left for the engine, and wrong values say what is wrong")
{
    Options options;
    std::string error;
    CHECK(read(options, {"--frames", "10"}, &error) == 0);
    CHECK(error.empty()); // not ours: no complaint
    CHECK(read(options, {}, &error) == 0);

    CHECK(read(options, {"--resolution", "8k"}, &error) == 0);
    CHECK(error.find("720p, 1080p, 1440p or 4k") != std::string::npos);
    CHECK(read(options, {"--window", "maximised"}, &error) == 0);
    CHECK(error.find("windowed, borderless or fullscreen") != std::string::npos);
    CHECK(read(options, {"--preset", "max"}, &error) == 0);
    CHECK(error.find("low, medium, high or ultra") != std::string::npos);
    CHECK(read(options, {"--seconds", "soon"}, &error) == 0);
    CHECK(error.find("--seconds") != std::string::npos);
    CHECK(read(options, {"--seconds", "0"}, &error) == 0);
    CHECK(read(options, {"--seconds", "99999"}, &error) == 0);
    CHECK(read(options, {"--seed", "-1"}, &error) == 0);
    CHECK(read(options, {"--scene", ","}, &error) == 0);
    CHECK(read(options, {"--resolution"}, &error) == 0);
    CHECK(error.find("needs a value") != std::string::npos);
    CHECK(std::string(options.resolution.name) == "1080p"); // nothing wrong changed anything
}

TEST_CASE("the names of the choices are what the command line takes, and --help lists every option")
{
    CHECK(std::string(windowName(WindowChoice::Windowed)) == "windowed");
    CHECK(std::string(windowName(WindowChoice::Borderless)) == "borderless");
    CHECK(std::string(windowName(WindowChoice::Fullscreen)) == "fullscreen");
    CHECK(std::string(presetName(Preset::Low)) == "low");
    CHECK(std::string(presetName(Preset::Medium)) == "medium");
    CHECK(std::string(presetName(Preset::High)) == "high");
    CHECK(std::string(presetName(Preset::Ultra)) == "ultra");
    const std::string usage = usageText();
    for (const char* option : {"--resolution", "--window", "--preset", "--scene", "--seconds", "--quick", "--results", "--profile-dir", "--seed", "--assets"}) {
        CHECK(usage.find(option) != std::string::npos);
    }
}

TEST_CASE("--check-world takes one word and is off by default")
{
    Options options;
    std::string error;
    CHECK_FALSE(options.checkWorld);
    CHECK(read(options, {"--check-world"}, &error) == 1);
    CHECK(options.checkWorld);
    CHECK(error.empty());
}

TEST_CASE("--check-camera takes one word")
{
    Options options;
    std::string error;
    CHECK_FALSE(options.checkCamera);
    CHECK(read(options, {"--check-camera"}, &error) == 1);
    CHECK(options.checkCamera);
}

TEST_CASE("--stress takes one word, and --load takes a number in range")
{
    Options options;
    std::string error;
    CHECK_FALSE(options.stress);
    CHECK(options.loadScale == 1.0f);
    CHECK(read(options, {"--stress"}, &error) == 1);
    CHECK(options.stress);
    CHECK(read(options, {"--load", "2.5"}, &error) == 2);
    CHECK(options.loadScale == doctest::Approx(2.5f));
    CHECK(read(options, {"--load", "0"}, &error) == 0);
    CHECK_FALSE(error.empty());
    CHECK(read(options, {"--load", "99"}, &error) == 0);
    CHECK(read(options, {"--load", "x"}, &error) == 0);
    CHECK(options.loadScale == doctest::Approx(2.5f)); // a bad value changes nothing
}

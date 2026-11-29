// Tests of CommandLine: the options every Lens program understands, and what is left for the game.
#include <doctest/doctest.h>

#include <stdexcept>
#include <string>
#include <vector>
#include "engine/app/CommandLine.hpp"

using namespace Lens::Internal;

namespace {

    ParsedCommandLine parse(std::vector<std::string> arguments)
    {
        return parseCommandLine(arguments);
    }

} // namespace

TEST_CASE("no arguments means no options and nothing left over")
{
    const ParsedCommandLine parsed = parse({});
    CHECK(parsed.options.project.empty());
    CHECK_FALSE(parsed.options.headless);
    CHECK(parsed.options.backend.empty());
    CHECK(parsed.options.frames == -1);
    CHECK(parsed.options.settingsFile.empty());
    CHECK(parsed.options.msaa == 0);
    CHECK_FALSE(parsed.options.devtools);
    CHECK(parsed.options.screenshot.empty());
    CHECK_FALSE(parsed.options.fixedTime.has_value());
    CHECK_FALSE(parsed.options.help);
    CHECK(parsed.rest.empty());
}

TEST_CASE("every option of the engine is read, with its value after a space or after an equals sign")
{
    const ParsedCommandLine spaced = parse({"--project", "game/lens.json", "--headless", "--backend", "null", "--frames", "120", "--settings", "s.json",
                                            "--msaa", "4", "--devtools", "--screenshot", "out.png", "--fixed-time", "2.5", "--help"});
    CHECK(spaced.options.project == "game/lens.json");
    CHECK(spaced.options.headless);
    CHECK(spaced.options.backend == "null");
    CHECK(spaced.options.frames == 120);
    CHECK(spaced.options.settingsFile == "s.json");
    CHECK(spaced.options.msaa == 4);
    CHECK(spaced.options.devtools);
    CHECK(spaced.options.screenshot == "out.png");
    REQUIRE(spaced.options.fixedTime.has_value());
    CHECK(*spaced.options.fixedTime == 2.5);
    CHECK(spaced.options.help);
    CHECK(spaced.rest.empty());

    const ParsedCommandLine joined = parse({"--frames=7", "--backend=vulkan", "--screenshot=a b.png"});
    CHECK(joined.options.frames == 7);
    CHECK(joined.options.backend == "vulkan");
    CHECK(joined.options.screenshot == "a b.png");
}

TEST_CASE("--inspect takes the socket to listen on, and --inspect-wait holds the engine at frame 0 for the tool")
{
    const ParsedCommandLine plain = parse({"--inspect", "/tmp/lens.sock"});
    CHECK(plain.options.inspect == "/tmp/lens.sock");
    CHECK_FALSE(plain.options.inspectWait);
    const ParsedCommandLine waiting = parse({"--inspect=/tmp/a.sock", "--inspect-wait"});
    CHECK(waiting.options.inspect == "/tmp/a.sock");
    CHECK(waiting.options.inspectWait);
    CHECK(parse({}).options.inspect.empty());
}

TEST_CASE("--inspect-goldens names the folder of golden pictures, and is empty (the default folder) without it")
{
    CHECK(parse({"--inspect=/tmp/a.sock"}).options.inspectGoldens.empty());
    CHECK(parse({"--inspect=/tmp/a.sock", "--inspect-goldens=/tmp/g"}).options.inspectGoldens == "/tmp/g");
    CHECK_THROWS_AS(parse({"--inspect-goldens"}), std::invalid_argument);
}

TEST_CASE("--inspect-scenes names the folder of scene files of the inspection tool, and is empty (the default folder) without it")
{
    CHECK(parse({"--inspect=/tmp/a.sock"}).options.inspectScenes.empty());
    CHECK(parse({"--inspect=/tmp/a.sock", "--inspect-scenes=/tmp/s"}).options.inspectScenes == "/tmp/s");
    CHECK_THROWS_AS(parse({"--inspect-scenes"}), std::invalid_argument);
}

TEST_CASE("--inspect-wait without --inspect is refused, and says what it needs")
{
    CHECK_THROWS_WITH_AS(parse({"--inspect-wait"}), doctest::Contains("needs --inspect PATH"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(parse({"--inspect"}), doctest::Contains("--inspect"), std::invalid_argument); // a path is needed
}

TEST_CASE("-h is --help")
{
    CHECK(parse({"-h"}).options.help);
}

TEST_CASE("what the engine does not know is kept, in order, for the game")
{
    const ParsedCommandLine parsed = parse({"--seed", "5", "--headless", "level.json", "--selftest", "--frames", "3", "model.glb"});
    CHECK(parsed.options.headless);
    CHECK(parsed.options.frames == 3);
    const std::vector<std::string> expected{"--seed", "5", "level.json", "--selftest", "model.glb"};
    CHECK(parsed.rest == expected);
}

TEST_CASE("an option without its value, or with a value it cannot use, is refused and named")
{
    CHECK_THROWS_WITH_AS(static_cast<void>(parse({"--frames"})), doctest::Contains("--frames needs a value"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(static_cast<void>(parse({"--project"})), doctest::Contains("--project needs a value"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(static_cast<void>(parse({"--frames", "many"})), doctest::Contains("--frames needs a whole number, not 'many'"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(static_cast<void>(parse({"--frames", "3x"})), doctest::Contains("not '3x'"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(static_cast<void>(parse({"--frames", "-4"})), doctest::Contains("not negative"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(static_cast<void>(parse({"--msaa", "3"})), doctest::Contains("--msaa must be 1, 2, 4 or 8"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(static_cast<void>(parse({"--backend", "metal"})), doctest::Contains("--backend must be auto, vulkan or null, not 'metal'"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(static_cast<void>(parse({"--fixed-time", "soon"})), doctest::Contains("--fixed-time needs a number"), std::invalid_argument);
}

TEST_CASE("the usage lists every option")
{
    const std::string usage = engineUsage();
    for (const char* option : {"--project", "--headless", "--backend", "--frames", "--settings", "--msaa", "--devtools", "--screenshot", "--fixed-time", "--help"}) {
        CHECK(usage.find(option) != std::string::npos);
    }
}

TEST_CASE("the profile options are read, and the ones that only make sense with an output folder are refused without it")
{
    const ParsedCommandLine parsed = parse({"--profile-out", "runs/one", "--profile-frames", "600", "--profile-warmup=60"});
    CHECK(parsed.options.profileOut == "runs/one");
    CHECK(parsed.options.profileFrames == 600);
    CHECK(parsed.options.profileWarmup == 60);

    CHECK(parse({}).options.profileFrames == 0);
    CHECK_THROWS_WITH_AS(parse({"--profile-frames", "10"}), doctest::Contains("--profile-out"), std::invalid_argument);
    CHECK_THROWS_WITH_AS(parse({"--profile-warmup", "10"}), doctest::Contains("--profile-out"), std::invalid_argument);
    CHECK_THROWS_AS(parse({"--profile-out", "d", "--profile-frames", "-1"}), std::invalid_argument);
    CHECK_THROWS_AS(parse({"--profile-out", "d", "--profile-frames", "1000000"}), std::invalid_argument);
    CHECK_THROWS_AS(parse({"--profile-out", "d", "--profile-warmup", "-5"}), std::invalid_argument);
    CHECK_THROWS_AS(parse({"--profile-out", "d", "--profile-frames", "many"}), std::invalid_argument);
    CHECK_THROWS_AS(parse({"--profile-out"}), std::invalid_argument);
}

TEST_CASE("the help text lists the profile options")
{
    const std::string usage = engineUsage();
    for (const char* option : {"--profile-out", "--profile-frames", "--profile-warmup"}) CHECK(usage.find(option) != std::string::npos);
}

// End-to-end: an installed Lens can be found and used by another project, the way a user would do it with find_package(Lens).
// The installed library does not carry the Vulkan loader with it yet (see docs/roadmap.md, phase 10), so the program that uses it is told where
// the loader is, the way a user's machine has it installed system-wide.
#include <doctest/doctest.h>

#include <cstdlib>
#include <filesystem>
#include <string>
#include "Programs.hpp"

using namespace LensTest;
namespace fs = std::filesystem;

namespace {

    // Runs CMake with these arguments, and fails the test with its output if it does not succeed.
    std::string cmake(const char* what, const std::vector<std::string>& arguments)
    {
        const ProcessResult result = runProcess(LENS_CMAKE_COMMAND, arguments);
        INFO(what << " failed:\n" << result.output);
        REQUIRE(result.started);
        REQUIRE(result.exitCode == 0);
        return result.output;
    }

    Environment loaderEnvironment()
    {
        const std::string loader = LENS_VULKAN_LOADER_DIR;
        if (loader.empty()) return {};
#if defined(_WIN32)
        const char separator = ';';
#else
        const char separator = ':';
#endif
        const char* path = std::getenv("PATH");
        return {{"DYLD_LIBRARY_PATH", loader}, {"LD_LIBRARY_PATH", loader}, {"PATH", loader + separator + (path != nullptr ? path : "")}};
    }

} // namespace

TEST_CASE("an installed Lens can be found and used by another project")
{
    const fs::path work = fs::temp_directory_path() / "lens_e2e_install_and_use";
    const fs::path prefix = work / "install";
    const fs::path consumerBuild = work / "consumer";
    fs::remove_all(work);

    cmake("installing Lens", {"--install", LENS_BUILD_DIR, "--prefix", prefix.string()});
    CHECK(fs::exists(prefix / "include" / "lens" / "lens.hpp"));

    cmake("configuring the program that uses Lens",
          {"-S", LENS_CONSUMER_DIR, "-B", consumerBuild.string(), "-G", "Ninja", "-DCMAKE_PREFIX_PATH=" + prefix.string(), "-DCMAKE_BUILD_TYPE=Release"});
    cmake("building the program that uses Lens", {"--build", consumerBuild.string()});

    fs::path consumer = consumerBuild / "consumer";
    if (!fs::exists(consumer)) consumer = consumerBuild / "consumer.exe";
    REQUIRE(fs::exists(consumer));

    const ProcessResult ran = runProcess(consumer, {}, loaderEnvironment());
    INFO(ran.output);
    REQUIRE(ran.started);
    CHECK(ran.exitCode == 0);
    CHECK(matches(ran.output, "consumer ok: Lens [0-9.]+, 2 entities, 1 frame"));

    // The same package used the way a game does: no main(), the engine finds the Entity type and the Game, and the project file builds in as the default.
    fs::path game = consumerBuild / "consumer_game";
    if (!fs::exists(game)) game = consumerBuild / "consumer_game.exe";
    REQUIRE(fs::exists(game));
    const ProcessResult played = runProcess(game, {"--headless", "--frames", "4"}, loaderEnvironment());
    INFO(played.output);
    REQUIRE(played.started);
    CHECK(played.exitCode == 0);
    CHECK(matches(played.output, "consumer game started: Consumer game, 1 entities"));
    CHECK(matches(played.output, "consumer game ok: 4 updates"));
    const ProcessResult help = runProcess(game, {"--help"}, loaderEnvironment());
    CHECK(help.exitCode == 0);
    CHECK(matches(help.output, "--frames"));
    fs::remove_all(work);
}

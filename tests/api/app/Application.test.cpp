// Tests of the public API: Application. A whole game run by the engine through the shared library: the command line, the project file, the startup
// scene and the frame loop, with an entity type that registered itself with LENS_ENTITY.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <lens/lens.hpp>
#include <string>
#include <vector>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;
namespace fs = std::filesystem;

namespace {

    int started = 0;
    int updated = 0;

    class Heartbeat final : public Entity {
    public:
        void onStart() override { ++started; }
        void onUpdate() override { ++updated; }
    };
    LENS_ENTITY(Heartbeat);

    int runWith(const std::vector<std::string>& arguments)
    {
        std::vector<std::string> all{"game"};
        all.insert(all.end(), arguments.begin(), arguments.end());
        std::vector<char*> argv;
        for (std::string& argument : all) argv.push_back(argument.data());
        return runApplication(static_cast<int>(argv.size()), argv.data());
    }

} // namespace

TEST_CASE("runApplication runs the startup scene of a project for the frames asked for")
{
    const fs::path folder = fs::temp_directory_path() / "lens_api_game";
    fs::create_directories(folder);
    std::ofstream(folder / "lens.json") << R"({ "title": "Api game", "startupScene": "start.json", "device": { "backend": "null" } })";
    std::ofstream(folder / "start.json") << R"({ "entities": [ { "name": "Beat", "type": "Heartbeat" } ] })";
    started = 0;
    updated = 0;

    CHECK(runWith({"--headless", "--project", (folder / "lens.json").string(), "--frames", "6"}) == 0);
    CHECK(started == 1);
    CHECK(updated == 6);
    fs::remove_all(folder);
}

TEST_CASE("runApplication returns 0 for --help and 2 for a wrong command line")
{
    CHECK(runWith({"--help"}) == 0);
    CHECK(runWith({"--frames", "soon"}) == 2);
    CHECK(runWith({"--unheard-of"}) == 2);
}

TEST_CASE("runApplication returns 1 when the project cannot be used")
{
    CHECK(runWith({"--headless", "--backend", "null", "--project", "/definitely/not/here/lens.json"}) == 1);
}

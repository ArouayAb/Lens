// Tests of ProjectConfig: the project file (lens.json) and where it is looked for.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include "engine/app/ProjectConfig.hpp"
#include "data/TestResources.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;
namespace fs = std::filesystem;

namespace {

    // A project file with this text, in a folder of its own that no other test uses.
    fs::path writeProject(const std::string& content)
    {
        const fs::path folder = fs::temp_directory_path() / uniqueName("lens_project");
        fs::create_directories(folder);
        std::ofstream(folder / "lens.json") << content;
        return folder / "lens.json";
    }

} // namespace

TEST_CASE("an empty project has the defaults")
{
    const fs::path file = writeProject("{}");
    const ProjectConfig config = loadProjectConfig(file);
    CHECK(config.title == "Lens");
    CHECK(config.startupScene.empty());
    CHECK(config.settingsFile.empty());
    CHECK(config.resizable);
    CHECK(config.backend.empty());
    CHECK(config.validation);
    CHECK(config.directory == fs::absolute(file).parent_path());
    CHECK(config.settings.graphics.msaa == EngineSettings{}.graphics.msaa);
    fs::remove_all(file.parent_path());
}

TEST_CASE("every key of a project is read, and the startup scene is found relative to the project file")
{
    const fs::path file = writeProject(R"({
        // comments are allowed
        "title": "Collector",
        "startupScene": "scenes/main.json",
        "settingsFile": "collector.json",
        "window": { "resizable": false },
        "device": { "backend": "null", "validation": false },
        "settings": { "graphics": { "msaa": 4, "vsync": "off" }, "developer": { "enabled": true } }
    })");
    const ProjectConfig config = loadProjectConfig(file);
    CHECK(config.title == "Collector");
    CHECK(config.startupScene == fs::absolute(file).parent_path() / "scenes" / "main.json");
    CHECK(config.settingsFile == "collector.json");
    CHECK_FALSE(config.resizable);
    CHECK(config.backend == "null");
    CHECK_FALSE(config.validation);
    CHECK(config.settings.graphics.msaa == 4);
    CHECK(config.settings.graphics.vsync == VsyncMode::Off);
    CHECK(config.settings.developer.enabled);
    fs::remove_all(file.parent_path());
}

TEST_CASE("a key that does not exist is an error that names the file and the key, so a typo is never ignored")
{
    const fs::path file = writeProject(R"({ "tilte": "Oops" })");
    CHECK_THROWS_WITH_AS(static_cast<void>(loadProjectConfig(file)), doctest::Contains("unknown key 'tilte'"), std::runtime_error);
    CHECK_THROWS_WITH_AS(static_cast<void>(loadProjectConfig(file)), doctest::Contains("lens_project"), std::runtime_error);
    fs::remove_all(file.parent_path());

    const fs::path nested = writeProject(R"({ "window": { "resizeable": true } })");
    CHECK_THROWS_WITH_AS(static_cast<void>(loadProjectConfig(nested)), doctest::Contains("unknown key 'window.resizeable'"), std::runtime_error);
    fs::remove_all(nested.parent_path());
}

TEST_CASE("values of the wrong kind are errors that say what was expected")
{
    const auto fails = [](const std::string& json, const char* expected) {
        const fs::path file = writeProject(json);
        CHECK_THROWS_WITH_AS(static_cast<void>(loadProjectConfig(file)), doctest::Contains(expected), std::runtime_error);
        fs::remove_all(file.parent_path());
    };
    fails(R"({ "title": 5 })", "'title' must be a text");
    fails(R"({ "window": { "resizable": "yes" } })", "'resizable' must be true or false");
    fails(R"({ "window": 3 })", "'window' must be an object");
    fails(R"({ "device": { "backend": "metal" } })", "device.backend must be");
    fails(R"({ "settings": [] })", "'settings' must be an object");
    fails(R"([1, 2])", "must contain a JSON object");
    fails(R"({ "title": )", "is not valid JSON");
}

TEST_CASE("a project file that is not there is an error that names it")
{
    CHECK_THROWS_WITH_AS(static_cast<void>(loadProjectConfig("/definitely/not/here/lens.json")), doctest::Contains("/definitely/not/here/lens.json"), std::runtime_error);
}

TEST_CASE("the project file is the one asked for, or lens.json next to the program, and a game may have none")
{
    const fs::path file = writeProject("{}");
    const fs::path folder = file.parent_path();

    // Asked for by name: that one, and it must exist.
    CHECK(*findProjectFile(file.string(), "") == file);
    CHECK_THROWS_WITH_AS(static_cast<void>(findProjectFile("/definitely/not/here.json", "")), doctest::Contains("does not exist"), std::runtime_error);

    // Not asked for: lens.json in the program's folder.
    const auto found = findProjectFile("", folder);
    REQUIRE(found.has_value());
    CHECK(*found == folder / "lens.json");

    // A folder without one: none (unless the folder the tests run in has one).
    const fs::path empty = fs::temp_directory_path() / uniqueName("lens_no_project");
    fs::create_directories(empty);
    if (!fs::exists(fs::current_path() / "lens.json")) CHECK_FALSE(findProjectFile("", empty).has_value());
    fs::remove_all(empty);
    fs::remove_all(folder);
}

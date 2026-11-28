// Tests of UserDirectories: where the player's settings live, and the name of a game's file.
#include <doctest/doctest.h>

#include <filesystem>
#include <string>
#include "platform/files/UserDirectories.hpp"
#include "process/ScopedEnvironment.hpp"
#include "data/TestResources.hpp"

using namespace Lens::Internal;
using namespace LensTest;
namespace fs = std::filesystem;

TEST_CASE("the settings file of a game is named after its title")
{
    CHECK(settingsFileNameFor("Collector") == "collector_settings.json");
    CHECK(settingsFileNameFor("My Game!") == "my_game_settings.json");
    CHECK(settingsFileNameFor("Lens 3D") == "lens_3d_settings.json");
    CHECK(settingsFileNameFor("  a -- b  ") == "a_b_settings.json");
}

TEST_CASE("a title with nothing usable in it still gives a file name")
{
    CHECK(settingsFileNameFor("") == "lens_settings.json");
    CHECK(settingsFileNameFor("!!!") == "lens_settings.json");
}

TEST_CASE("the settings folder is made, and is inside the user's own folders, not the current one")
{
    const fs::path home = fs::temp_directory_path() / uniqueName("lens_home");
    fs::create_directories(home);
    const ScopedEnvironment homeVariable("HOME", home.string().c_str());
    const ScopedEnvironment configVariable("XDG_CONFIG_HOME", nullptr);
    const ScopedEnvironment appData("APPDATA", home.string().c_str());

    const fs::path folder = userSettingsDirectory();
    CHECK(fs::is_directory(folder));
    CHECK(folder.string().find(home.string()) == 0);
#if defined(__linux__)
    const char* const expectedName = "lens";
#else
    const char* const expectedName = "Lens";
#endif
    CHECK(folder.filename() == expectedName);
    fs::remove_all(home);
}

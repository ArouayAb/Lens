// Tests of SceneLoader.
#include <doctest/doctest.h>

#include "NullWorld.hpp"
#include "engine/SceneLoader.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

TEST_CASE("scene file materials can set their texture options")
{
    const auto write = [](const std::string& name, const std::string& json) {
        const auto path = std::filesystem::temp_directory_path() / name;
        std::ofstream(path) << json;
        return path;
    };
    const std::string image = std::string(LENS_RESOURCE_DIR) + "/models/checker.png"; // 64x64: 7 mip levels

    World world;
    const size_t before = world.device.stats().textureMipLevels;

    SUBCASE("defaults give a full mip chain") {
        const auto path = write("lens_tex_default.json", R"({ "materials": [ { "name": "a", "image": ")" + image + R"(" } ] })");
        loadSceneFile(path, world.scene, world.assets, world.registry);
        std::filesystem::remove(path);
        CHECK(world.device.stats().textureMipLevels == before + 7);
    }
    SUBCASE("mipmaps can be turned off, filter and wrap can be chosen") {
        const auto path = write("lens_tex_options.json", R"({ "materials": [ { "name": "b", "image": ")" + image +
                                R"(", "mipmaps": false, "filter": "nearest", "wrap": ["clamp", "mirror"], "anisotropy": 4 } ] })");
        loadSceneFile(path, world.scene, world.assets, world.registry);
        std::filesystem::remove(path);
        CHECK(world.device.stats().textureMipLevels == before + 1);
        CHECK(world.assets.findMaterial("b").valid());
    }
    SUBCASE("wrap can be one name for both directions") {
        const auto path = write("lens_tex_wrap.json", R"({ "materials": [ { "name": "c", "image": ")" + image + R"(", "wrap": "clamp" } ] })");
        CHECK_NOTHROW(loadSceneFile(path, world.scene, world.assets, world.registry));
        std::filesystem::remove(path);
    }
    SUBCASE("mistakes name the file and the problem") {
        const auto check = [&](const std::string& options, const std::string& expected) {
            const auto path = write("lens_tex_bad.json", R"({ "materials": [ { "name": "x", "image": ")" + image + R"(", )" + options + " } ] }");
            CHECK_THROWS_WITH_AS(static_cast<void>(loadSceneFile(path, world.scene, world.assets, world.registry)),
                                 doctest::Contains(expected.c_str()), std::runtime_error);
            std::filesystem::remove(path);
        };
        check(R"("filter": "bilinear")", "unknown filter 'bilinear'");
        check(R"("wrap": "tile")", "unknown wrap 'tile'");
        check(R"("wrap": ["repeat"])", "[horizontal, vertical]");
        check(R"("anisotropy": 0)", "anisotropy must be at least 1");
        check(R"("mipmaps": "yes")", "lens_tex_bad.json");
    }
}

TEST_CASE("scene files can set the sun's colour and intensity, point lights and the ambient light")
{
    const auto write = [](const std::string& name, const std::string& json) {
        const auto path = std::filesystem::temp_directory_path() / name;
        std::ofstream(path) << json;
        return path;
    };
    World world;

    SUBCASE("everything") {
        const auto path = write("lens_light_scene.json", R"({
            "ambient": [0.1, 0.2, 0.3],
            "entities": [
                { "name": "Sun", "light": { "direction": [0, -1, 0], "color": [1, 0.5, 0.25], "intensity": 2 } },
                { "name": "Lamp", "transform": { "position": [1, 2, 3] }, "pointLight": { "color": [1, 0, 0], "intensity": 6, "radius": 9 } },
                { "name": "Default lamp", "pointLight": {} }
            ]
        })");
        loadSceneFile(path, world.scene, world.assets, world.registry);
        std::filesystem::remove(path);

        CHECK(world.scene.ambient().b == doctest::Approx(0.3f));
        const DirectionalLight sun = world.scene.light(world.scene.find("Sun"));
        CHECK(sun.color.g == doctest::Approx(0.5f));
        CHECK(sun.intensity == doctest::Approx(2.0f));
        const PointLight lamp = world.scene.pointLight(world.scene.find("Lamp"));
        CHECK(lamp.color.r == doctest::Approx(1.0f));
        CHECK(lamp.intensity == doctest::Approx(6.0f));
        CHECK(lamp.radius == doctest::Approx(9.0f));
        const PointLight defaults = world.scene.pointLight(world.scene.find("Default lamp"));
        CHECK(defaults.intensity == doctest::Approx(PointLight{}.intensity)); // what the file leaves out keeps its default
    }
    SUBCASE("mistakes name the file and the problem") {
        const auto check = [&](const std::string& entity, const std::string& expected) {
            const auto path = write("lens_light_bad.json", R"({ "entities": [ )" + entity + " ] }");
            CHECK_THROWS_WITH_AS(static_cast<void>(loadSceneFile(path, world.scene, world.assets, world.registry)),
                                 doctest::Contains(expected.c_str()), std::runtime_error);
            std::filesystem::remove(path);
        };
        check(R"({ "light": { "color": [1, 2] } })", "light color must be [red, green, blue]");
        check(R"({ "pointLight": { "color": "red" } })", "pointLight color must be [red, green, blue]");
        check(R"({ "pointLight": { "intensity": -1 } })", "pointLight intensity must not be negative");
        check(R"({ "pointLight": { "radius": 0 } })", "pointLight radius must be more than 0");
        check(R"({ "light": { "intensity": -0.5 } })", "light intensity must not be negative");
    }
}

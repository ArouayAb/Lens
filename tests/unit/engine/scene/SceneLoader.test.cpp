// Tests of SceneLoader: building a scene from a JSON file.
#include <doctest/doctest.h>

#include <filesystem>
#include <string>
#include "fixtures/NullWorld.hpp"
#include "data/TestResources.hpp"
#include "engine/scene/SceneLoader.hpp"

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
    SUBCASE("a material that fails after its pictures were loaded gives them back") {
        const auto path = write("lens_tex_leak.json", R"({ "materials": [ { "name": "x", "image": ")" + image + R"(", "alphaMode": "see-through" } ] })");
        const size_t texturesBefore = world.assets.textureCount();
        CHECK_THROWS_AS(static_cast<void>(loadSceneFile(path, world.scene, world.assets, world.registry)), std::runtime_error);
        std::filesystem::remove(path);
        CHECK(world.assets.textureCount() == texturesBefore);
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

namespace {

    struct Loading {
        Rhi::Null::NullDevice device;
        AssetsImpl assets{device};
        EntityTypeRegistry registry;
        SceneImpl scene{assets, registry};

        Loading() { registerBuiltinEntities(registry); }

        size_t load(const std::string& json)
        {
            const auto path = writeTempFile("lens_scene_loader.json", json);
            struct Remove {
                std::filesystem::path path;
                ~Remove() { std::filesystem::remove(path); }
            } remove{path};
            return loadSceneFile(path, scene, assets, registry);
        }
    };

} // namespace

TEST_CASE("a scene file that is not JSON is reported with the file name")
{
    Loading loading;
    CHECK_THROWS_WITH_AS(static_cast<void>(loading.load("{ not json")), doctest::Contains("is not valid JSON"), std::runtime_error);
    CHECK_THROWS_WITH_AS(static_cast<void>(loadSceneFile("/definitely/not/here.json", loading.scene, loading.assets, loading.registry)),
                         doctest::Contains("cannot be opened"), std::runtime_error);
}

TEST_CASE("a scene file can give the scene a sky made of colours, and leaves the rest of the sky as it is by default")
{
    Loading loading;
    loading.load(R"({ "environment": { "sky": { "zenith": [0, 0, 1], "sunGlowStrength": 2, "intensity": 0.5 } } })");
    const Environment* environment = loading.assets.environment(loading.scene.environment());
    REQUIRE(environment != nullptr);
    REQUIRE(environment->sky().has_value());
    CHECK(environment->sky()->zenith.b == doctest::Approx(1.0f));
    CHECK(environment->sky()->sunGlowStrength == doctest::Approx(2.0f));
    CHECK(environment->sky()->intensity == doctest::Approx(0.5f));
    CHECK(environment->sky()->horizon.r == doctest::Approx(SkyDesc{}.horizon.r)); // left out: the default

    Loading without;
    without.load(R"({ "entities": [ { "name": "A" } ] })");
    CHECK_FALSE(without.scene.environment().valid()); // opt-in
}

TEST_CASE("a scene file's environment needs exactly one of a sky and a file, and its numbers must make sense")
{
    Loading loading;
    CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(R"({ "environment": {} })")), doctest::Contains("one of"), std::runtime_error);
    CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(R"({ "environment": { "sky": {}, "file": "x.hdr" } })")), doctest::Contains("one of"), std::runtime_error);
    CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(R"({ "environment": { "sky": { "zenith": [1, 2] } } })")), doctest::Contains("environment zenith"), std::runtime_error);
    CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(R"({ "environment": { "sky": { "intensity": -1 } } })")), doctest::Contains("must not be negative"), std::runtime_error);
    CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(R"({ "environment": 3 })")), doctest::Contains("must be an object"), std::runtime_error);
}

TEST_CASE("comments are allowed in a scene file")
{
    Loading loading;
    CHECK(loading.load("{ // a comment\n \"entities\": [ { \"name\": \"A\" } ] }") == 1);
}

TEST_CASE("a material in a scene file can be described with colours, factors and an alpha mode")
{
    Loading loading;
    loading.load(R"({ "materials": [
        { "name": "tinted", "baseColor": [0.5, 0.25, 0.125] },
        { "name": "see-through", "baseColor": [1, 1, 1, 0.4], "alphaMode": "blend", "doubleSided": true, "alphaCutoff": 0.3 },
        { "name": "cut-out", "alphaMode": "mask" },
        { "name": "solid", "alphaMode": "opaque", "metallic": 0.7, "roughness": 0.2, "emissive": [1, 0.5, 0], "normalScale": 0.5, "occlusionStrength": 0.25 }
    ] })");

    const auto desc = [&](const char* name) -> const MaterialDesc& { return loading.assets.material(loading.assets.findMaterial(name)).description(); };
    CHECK(desc("tinted").baseColor.g == 0.25f);
    CHECK(desc("tinted").baseColor.a == 1.0f); // three numbers: opaque
    CHECK(desc("see-through").baseColor.a == doctest::Approx(0.4f));
    CHECK(desc("see-through").alphaMode == AlphaMode::Blend);
    CHECK(desc("see-through").doubleSided);
    CHECK(desc("see-through").alphaCutoff == doctest::Approx(0.3f));
    CHECK(desc("cut-out").alphaMode == AlphaMode::Mask);
    CHECK(desc("solid").alphaMode == AlphaMode::Opaque);
    CHECK(desc("solid").metallic == doctest::Approx(0.7f));
    CHECK(desc("solid").roughness == doctest::Approx(0.2f));
    CHECK(desc("solid").emissive.g == doctest::Approx(0.5f));
    CHECK(desc("solid").normalScale == doctest::Approx(0.5f));
    CHECK(desc("solid").occlusionStrength == doctest::Approx(0.25f));
}

TEST_CASE("a bad colour or alpha mode in a material names the problem")
{
    Loading loading;
    CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(R"({ "materials": [ { "name": "x", "baseColor": [1, 2] } ] })")),
                         doctest::Contains("baseColor"), std::runtime_error);
    CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(R"({ "materials": [ { "name": "y", "alphaMode": "frosted" } ] })")),
                         doctest::Contains("alphaMode 'frosted'"), std::runtime_error);
}

TEST_CASE("an entity setting must be a number, a text or three numbers")
{
    Loading loading;
    CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(R"({ "entities": [ { "name": "A", "type": "Spin", "speed": [1, 2]  } ] })")),
                         doctest::Contains("setting 'speed'"), std::runtime_error);
}

TEST_CASE("a model can be placed from a scene file, and a model that cannot be loaded is reported")
{
    Loading loading;
    const std::string good = std::string(R"({ "models": [ { "file": ")") + sampleModel + R"(", "transform": { "position": [1, 2, 3] } } ] })";
    CHECK(loading.load(good) == 3); // the root of the model and a node for each of its two meshes
    CHECK(loading.scene.entityCount() == 3);

    CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(R"({ "models": [ { "file": "/definitely/not/here.gltf" } ] })")),
                         doctest::Contains("/definitely/not/here.gltf"), std::runtime_error); // the importer says which file and why
}

TEST_CASE("unknown entity types, meshes and materials in a scene file are reported by name")
{
    Loading loading;
    CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(R"({ "entities": [ { "name": "A", "type": "Nope"  } ] })")),
                         doctest::Contains("Nope"), std::runtime_error);
    CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(R"({ "entities": [ { "name": "A", "mesh": "ghost" } ] })")), doctest::Contains("ghost"), std::runtime_error);
    CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(R"({ "entities": [ { "name": "A", "mesh": "cube", "material": "ghost" } ] })")), doctest::Contains("ghost"), std::runtime_error);
}

TEST_CASE("an entity in a scene file can have a parent, its transform is then relative to it")
{
    Loading loading;
    loading.load(R"({ "entities": [
        { "name": "Rig", "transform": { "position": [10, 0, 0], "scale": 2 } },
        { "name": "Camera", "parent": "Rig", "transform": { "position": [0, 1, 0] }, "camera": {} }
    ] })");
    const EntityId rig = loading.scene.find("Rig");
    const EntityId camera = loading.scene.find("Camera");
    CHECK(loading.scene.parent(camera) == rig);
    CHECK(loading.scene.transform(camera).position.y == doctest::Approx(1.0f)); // as written, relative to the rig
    CHECK(loading.scene.worldMatrix(camera)[3].x == doctest::Approx(10.0f));
    CHECK(loading.scene.worldMatrix(camera)[3].y == doctest::Approx(2.0f));    // the rig's scale makes the one unit two
}

TEST_CASE("an entity can have the entity of a model as its parent, and a model's root can be named")
{
    Loading loading;
    const std::string json = std::string(R"({ "models": [ { "name": "Crate model", "file": ")") + sampleModel + R"(" } ],
        "entities": [ { "name": "Hat", "parent": "Crate", "transform": { "position": [0, 1, 0] } } ] })";
    loading.load(json);
    CHECK(loading.scene.find("Crate model") != NullEntityId);
    CHECK(loading.scene.parent(loading.scene.find("Hat")) == loading.scene.find("Crate"));
}

TEST_CASE("a parent in a scene file must be defined before the entity, and must be a name")
{
    Loading loading;
    CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(R"({ "entities": [ { "name": "A", "parent": "Later" }, { "name": "Later" } ] })")),
                         doctest::Contains("'Later'"), std::runtime_error);
    CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(R"({ "entities": [ { "name": "A", "parent": 3 } ] })")),
                         doctest::Contains("not a name"), std::runtime_error);
}

TEST_CASE("an entity in a scene file can have a collider of each shape, with its size, offset, trigger and groups")
{
    Loading loading;
    loading.load(R"({ "entities": [
        { "name": "Crate", "collider": { "shape": "box", "size": [1, 2, 3], "offset": [0, 1, 0] } },
        { "name": "Coin", "collider": { "shape": "sphere", "size": 0.4, "trigger": true, "layer": 4, "mask": 2 } },
        { "name": "Hero", "collider": { "shape": "capsule", "size": [0.4, 0.6, 0] } },
        { "name": "Default", "collider": {} }
    ] })");
    const Collider crate = loading.scene.collider(loading.scene.find("Crate"));
    CHECK(crate.shape == ColliderShape::Box);
    CHECK(crate.size == Vec3{1.0f, 2.0f, 3.0f});
    CHECK(crate.offset == Vec3{0.0f, 1.0f, 0.0f});
    CHECK_FALSE(crate.trigger);

    const Collider coin = loading.scene.collider(loading.scene.find("Coin"));
    CHECK(coin.shape == ColliderShape::Sphere);
    CHECK(coin.size.x == doctest::Approx(0.4f)); // a number is the same on all three
    CHECK(coin.trigger);
    CHECK(coin.layer == 4);
    CHECK(coin.mask == 2);

    const Collider hero = loading.scene.collider(loading.scene.find("Hero"));
    CHECK(hero.shape == ColliderShape::Capsule);
    CHECK(hero.size.y == doctest::Approx(0.6f));

    const Collider defaults = loading.scene.collider(loading.scene.find("Default"));
    CHECK(defaults.shape == ColliderShape::Box);
    CHECK(defaults.size == Vec3{0.5f, 0.5f, 0.5f});
    CHECK(defaults.layer == 1);
    CHECK(defaults.mask == 0xFFFFFFFFu);
}

TEST_CASE("a collider in a scene file that makes no sense is reported with what is wrong")
{
    Loading loading;
    const auto fails = [&](const char* entry, const char* what) {
        CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(std::string(R"({ "entities": [ { "name": "A", "collider": )") + entry + " } ] }")), doctest::Contains(what),
                             std::runtime_error);
    };
    fails(R"({ "shape": "cone" })", "unknown collider shape 'cone' (use \"box\", \"sphere\" or \"capsule\")");
    fails(R"({ "shape": 3 })", "unknown collider shape");
    fails(R"({ "size": [1, 2] })", "collider size must be [x, y, z]");
    fails(R"({ "size": -1 })", "collider size must not be negative");
    fails(R"({ "offset": "up" })", "collider offset");
    fails(R"({ "trigger": "yes" })", "collider trigger must be true or false");
    fails(R"({ "layer": -1 })", "collider layer must be a whole number");
    fails(R"({ "mask": 1.5 })", "collider mask must be a whole number");
    fails("5", "collider must be an object");
}

TEST_CASE("an entity in a scene file can be a rigid body of each type, with its mass, friction and the rest")
{
    Loading loading;
    loading.load(R"({ "entities": [
        { "name": "Crate", "collider": { "shape": "box" }, "rigidBody": { "type": "dynamic", "mass": 3, "friction": 0.8, "restitution": 0.3,
          "linearDamping": 0.2, "angularDamping": 0.4, "gravityScale": 0.5, "lockRotation": true, "continuous": true } },
        { "name": "Floor", "collider": {}, "rigidBody": { "type": "static" } },
        { "name": "Lift", "collider": {}, "rigidBody": { "type": "kinematic" } },
        { "name": "Plain", "collider": {}, "rigidBody": {} }
    ] })");
    const RigidBody crate = loading.scene.rigidBody(loading.scene.find("Crate"));
    CHECK(crate.type == BodyType::Dynamic);
    CHECK(crate.mass == doctest::Approx(3.0f));
    CHECK(crate.friction == doctest::Approx(0.8f));
    CHECK(crate.restitution == doctest::Approx(0.3f));
    CHECK(crate.linearDamping == doctest::Approx(0.2f));
    CHECK(crate.angularDamping == doctest::Approx(0.4f));
    CHECK(crate.gravityScale == doctest::Approx(0.5f));
    CHECK(crate.lockRotation);
    CHECK(crate.continuous);
    CHECK(loading.scene.rigidBody(loading.scene.find("Floor")).type == BodyType::Static);
    CHECK(loading.scene.rigidBody(loading.scene.find("Lift")).type == BodyType::Kinematic);
    CHECK(loading.scene.rigidBody(loading.scene.find("Plain")) == RigidBody{}); // what is left out keeps its default
}

TEST_CASE("a rigid body in a scene file that makes no sense is reported with what is wrong")
{
    Loading loading;
    const auto fails = [&](const char* entry, const char* what) {
        CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(std::string(R"({ "entities": [ { "name": "A", "rigidBody": )") + entry + " } ] }")), doctest::Contains(what),
                             std::runtime_error);
    };
    fails(R"({ "type": "floating" })", "unknown rigidBody type 'floating' (use \"static\", \"dynamic\" or \"kinematic\")");
    fails(R"({ "type": 4 })", "unknown rigidBody type");
    fails(R"({ "mass": 0 })", "mass of a dynamic body must be more than 0");
    fails(R"({ "mass": -1 })", "rigidBody mass must not be negative");
    fails(R"({ "friction": -1 })", "rigidBody friction must not be negative");
    fails(R"({ "gravityScale": "none" })", "rigidBody gravityScale must be a number");
    fails(R"({ "lockRotation": 1 })", "rigidBody lockRotation must be true or false");
    fails("[1]", "rigidBody must be an object");
    CHECK_NOTHROW(static_cast<void>(loading.load(R"({ "entities": [ { "name": "B", "rigidBody": { "type": "static", "mass": 0 } } ] })"))); // no mass needed for a body that never moves
}

TEST_CASE("a scene file can list sounds, and entities can have an audio source that names one")
{
    Loading loading;
    const std::string click = (std::filesystem::path(LENS_RESOURCE_DIR) / "sounds" / "click.ogg").generic_string();
    loading.load(R"({ "sounds": [ { "name": "click", "file": ")" + click + R"(" }, { "name": "again", "file": ")" + click + R"(", "stream": true } ],
        "entities": [
            { "name": "Lamp", "audioSource": { "sound": "click", "volume": 0.5, "pitch": 1.5, "loop": true, "playOnStart": false, "spatial": false,
                                               "bus": "music", "minDistance": 2, "maxDistance": 9 } },
            { "name": "Plain", "audioSource": { "sound": "again" } }
        ] })");
    CHECK(loading.assets.findSound("click").valid());
    CHECK(loading.assets.findSound("again").valid());
    CHECK(loading.assets.findSound("click") != loading.assets.findSound("again")); // in memory, and streamed

    const AudioSource lamp = loading.scene.audioSource(loading.scene.find("Lamp"));
    CHECK(lamp.sound == loading.assets.findSound("click"));
    CHECK(lamp.volume == doctest::Approx(0.5f));
    CHECK(lamp.pitch == doctest::Approx(1.5f));
    CHECK(lamp.loop);
    CHECK_FALSE(lamp.playOnStart);
    CHECK_FALSE(lamp.spatial);
    CHECK(lamp.bus == AudioBus::Music);
    CHECK(lamp.minDistance == doctest::Approx(2.0f));
    CHECK(lamp.maxDistance == doctest::Approx(9.0f));

    const AudioSource plain = loading.scene.audioSource(loading.scene.find("Plain"));
    CHECK(plain == AudioSource{loading.assets.findSound("again")});
}

TEST_CASE("an entity in a scene file can have a behaviour and every kind of part at once")
{
    // Whatever the engine reads itself must not be handed to the entity's object as a setting: a part and a "type" in the same entry used to clash.
    Loading loading;
    const std::string click = (std::filesystem::path(LENS_RESOURCE_DIR) / "sounds" / "click.ogg").generic_string();
    loading.load(R"({ "sounds": [ { "name": "click", "file": ")" + click + R"(" } ],
        "entities": [
            { "name": "Everything", "type": "Spin", "speed": 90, "axis": [0, 1, 0],
              "mesh": "cube", "material": "white", "camera": {}, "light": {}, "pointLight": {}, "collider": {}, "rigidBody": {},
              "audioSource": { "sound": "click" } }
        ] })");
    const EntityId entity = loading.scene.find("Everything");
    CHECK(std::string(loading.scene.typeName(entity)) == "Spin");
    CHECK(loading.scene.hasMesh(entity));
    CHECK(loading.scene.hasCamera(entity));
    CHECK(loading.scene.hasLight(entity));
    CHECK(loading.scene.hasPointLight(entity));
    CHECK(loading.scene.hasCollider(entity));
    CHECK(loading.scene.hasRigidBody(entity));
    CHECK(loading.scene.hasAudioSource(entity));
}

TEST_CASE("a key that is neither the engine's nor a setting is still reported when the entry has a behaviour")
{
    Loading loading;
    CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(R"({ "entities": [ { "name": "A", "type": "Spin", "audioSourse": { "sound": "x" } } ] })")),
                         doctest::Contains("setting 'audioSourse'"), std::runtime_error);
}

TEST_CASE("sounds and audio sources in a scene file that are wrong are reported with what is wrong")
{
    const std::string click = (std::filesystem::path(LENS_RESOURCE_DIR) / "sounds" / "click.ogg").generic_string();
    const auto fails = [&](const std::string& json, const char* what) {
        Loading loading;
        CHECK_THROWS_WITH_AS(static_cast<void>(loading.load(json)), doctest::Contains(what), std::runtime_error);
    };
    const std::string sounds = R"("sounds": [ { "name": "click", "file": ")" + click + R"(" } ], )";
    const auto entity = [&](const char* source) { return "{ " + sounds + R"("entities": [ { "name": "A", "audioSource": )" + source + " } ] }"; };

    fails(R"({ "sounds": [ { "name": "x" } ] })", "needs a \"name\" and a \"file\"");
    fails(R"({ "sounds": [ { "name": "x", "file": "no_such_file.ogg" } ] })", "no_such_file.ogg");
    fails(R"({ "sounds": [ { "name": "x", "file": ")" + click + R"(", "stream": 3 } ] })", "stream must be true or false");
    fails(entity("3"), "must be an object");
    fails(entity("{}"), "the \"sound\"");
    fails(entity(R"({ "sound": "ghost" })"), "'ghost'");
    fails(entity(R"({ "sound": "click", "volume": -1 })"), "volume");
    fails(entity(R"({ "sound": "click", "pitch": 0 })"), "pitch must be more than 0");
    fails(entity(R"({ "sound": "click", "loop": "yes" })"), "loop must be true or false");
    fails(entity(R"({ "sound": "click", "bus": "bass" })"), "'bass'");
    fails(entity(R"({ "sound": "click", "minDistance": 5, "maxDistance": 2 })"), "maxDistance");
}

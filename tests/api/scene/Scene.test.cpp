// Tests of the public API: Scene. Written as a user of Lens would write them: public headers and the shared library only.
#include <doctest/doctest.h>

#include <filesystem>
#include <string>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

TEST_CASE("entities carry components and can be found by name")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const EntityId player = scene.createEntity("Player");
    scene.transform(player).position = {1.0f, 2.0f, 3.0f};
    const EntityId tree = scene.createEntity("Tree");

    CHECK(scene.entityCount() == 2);
    CHECK(scene.find("Player") == player);
    CHECK(scene.find("Nobody") == NullEntityId);
    CHECK(std::string(scene.name(player)) == "Player");
    CHECK(scene.transform(player).position == Vec3{1.0f, 2.0f, 3.0f});

    CHECK_FALSE(scene.hasMesh(tree));
    scene.setMesh(tree, engine->assets().cube());
    CHECK(scene.hasMesh(tree));
    CHECK(scene.meshRenderer(tree).mesh == engine->assets().cube());
    CHECK_FALSE(scene.hasCamera(tree));

    int visited = 0;
    scene.forEach([&](EntityId) { ++visited; });
    CHECK(visited == 2);

    scene.destroy(player);
    CHECK_FALSE(scene.exists(player));
    CHECK(scene.entityCount() == 1);
}

TEST_CASE("the fluent EntityRef helper builds entities in one expression")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const EntityId entity = scene.create("Box").setMesh(engine->assets().cube(), engine->assets().checkerMaterial()).setLight();
    CHECK(scene.hasMesh(entity));
    CHECK(scene.hasLight(entity));
    CHECK(scene.meshRenderer(entity).material == engine->assets().checkerMaterial());
}

TEST_CASE("destroying the active camera clears it")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const EntityId camera = scene.create("Camera").setCamera();
    scene.setActiveCamera(camera);
    CHECK(scene.activeCamera() == camera);

    scene.destroy(camera);
    CHECK(scene.activeCamera() == NullEntityId);
}

TEST_CASE("instantiating a model places its parts relative to the root transform")
{
    auto engine = makeNullEngine();
    const ModelHandle model = engine->assets().loadModel(sampleModel);
    REQUIRE(model.valid());

    Transform root;
    root.position = {10.0f, 0.0f, 0.0f};
    root.scale = Vec3{2.0f};
    const std::vector<EntityId> entities = engine->scene().instantiate(engine->assets(), model, root);

    REQUIRE(entities.size() == 3);
    Scene& scene = engine->scene();
    CHECK(std::string(scene.name(entities[0])) == "sample"); // the root is named after the file
    CHECK(scene.transform(entities[0]).position.x == doctest::Approx(10.0f));
    CHECK_FALSE(scene.hasMesh(entities[0]));

    CHECK(std::string(scene.name(entities[1])) == "Crate");
    CHECK(scene.parent(entities[1]) == entities[0]);
    CHECK(scene.hasMesh(entities[1]));
    CHECK(scene.transform(entities[1]).position.x == doctest::Approx(-1.5f)); // its own place in the model
    const Transform crate = scene.worldTransform(entities[1]);                // and where that is under the scaled root
    CHECK(crate.position.x == doctest::Approx(10.0f + 2.0f * -1.5f));
    CHECK(crate.scale.x == doctest::Approx(2.0f));
}

TEST_CASE("the demo scene file loads with its entities, camera, light and types")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    CHECK(scene.loadFile(demoScene) == 5);

    CHECK(scene.transform(scene.find("Floor")).scale.x == doctest::Approx(7.0f));
    const EntityId camera = scene.find("Camera");
    CHECK(scene.activeCamera() == camera);
    CHECK(scene.transform(camera).forward().y < 0.0f); // tilted down towards the scene
    CHECK(scene.hasLight(scene.find("Sun")));
    REQUIRE(scene.object(scene.find("Spinning cube")) != nullptr);
    CHECK(std::string(scene.typeName(scene.find("Spinning cube"))) == "Spin");
    CHECK(scene.transform(scene.find("Circling cube")).scale.x == doctest::Approx(0.4f)); // one number scales all axes
}

TEST_CASE("a scene file can place a glTF model and define a material from an image")
{
    auto engine = makeNullEngine();
    const auto path = writeScene("lens_api_scene_model.json", R"({
        "materials": [ { "name": "wood", "image": ")" LENS_RESOURCE_DIR R"(/models/checker.png" } ],
        "models": [ { "file": ")" LENS_RESOURCE_DIR R"(/models/sample.gltf", "transform": { "position": [0, 0, 5] } } ],
        "entities": [ { "name": "Box", "mesh": "cube", "material": "wood" } ]
    })");
    const long long created = engine->scene().loadFile(path.string().c_str());
    std::filesystem::remove(path);

    CHECK(created == 4); // the model's root and two nodes, plus the box
    CHECK(engine->assets().findMaterial("wood").valid());
    CHECK(engine->scene().worldTransform(engine->scene().find("Pyramid")).position.z == doctest::Approx(5.0f));
}

TEST_CASE("a scene file can define physically based materials, with or without pictures")
{
    auto engine = makeNullEngine();
    const std::string checker = LENS_RESOURCE_DIR "/models/checker.png";
    const auto path = writeScene("lens_api_scene_pbr.json", R"({
        "materials": [
            { "name": "gold", "baseColor": [1.0, 0.77, 0.34], "metallic": 1, "roughness": 0.3 },
            { "name": "lamp", "emissive": [2, 1, 0], "baseColor": [0, 0, 0, 1] },
            { "name": "glass", "baseColor": [0.8, 0.9, 1.0, 0.3], "alphaMode": "blend", "doubleSided": true },
            { "name": "bumpy", "image": ")" + checker + R"(", "normal": ")" + checker + R"(", "normalScale": 0.5, "occlusion": ")" + checker + R"(" }
        ],
        "entities": [ { "name": "Ball", "mesh": "cube", "material": "gold" } ]
    })");
    CHECK(engine->scene().loadFile(path.string().c_str()) == 1);
    std::filesystem::remove(path);
    for (const char* name : {"gold", "lamp", "glass", "bumpy"}) CHECK(engine->assets().findMaterial(name).valid());

    const auto bad = writeScene("lens_api_scene_pbr_bad.json", R"({ "materials": [ { "name": "x", "alphaMode": "frosted" } ] })");
    CHECK(engine->scene().loadFile(bad.string().c_str()) < 0);
    CHECK(std::string(lastError()).find("alphaMode") != std::string::npos);
    std::filesystem::remove(bad);
}

TEST_CASE("scene file errors name the file and the problem")
{
    auto engine = makeNullEngine();
    const auto check = [&](const std::string& file, const std::string& json, const std::string& expected) {
        const auto path = writeScene(file, json);
        CHECK(engine->scene().loadFile(path.string().c_str()) < 0);
        CHECK(std::string(lastError()).find(expected) != std::string::npos);
        std::filesystem::remove(path);
    };
    check("lens_api_bad_mesh.json", R"({ "entities": [ { "name": "A", "mesh": "dragon" } ] })", "unknown mesh 'dragon'");
    check("lens_api_bad_type.json", R"({ "entities": [ { "name": "A", "type": "Dance" } ] })", "Unknown entity type 'Dance'");
    check("lens_api_broken.json", R"({ "entities": [ )", "lens_api_broken"); // the file's name is in the message (with the suffix that makes it unique)
    check("lens_api_bad_vec.json", R"({ "entities": [ { "transform": { "position": [1, 2] } } ] })", "[x, y, z]");
}

TEST_CASE("the ambient light is set on the scene")
{
    auto engine = makeNullEngine();
    engine->scene().setAmbient({0.1f, 0.2f, 0.3f});
    CHECK(engine->scene().ambient().g == doctest::Approx(0.2f));
}

TEST_CASE("a scene file sets lights and a headless engine draws it")
{
    auto engine = makeNullEngine();
    const auto path = writeScene("lens_api_lights.json", R"({
        "ambient": [0.05, 0.05, 0.08],
        "entities": [
            { "name": "Sun", "light": { "direction": [0, -1, 0], "intensity": 0.4 } },
            { "name": "Red", "transform": { "position": [0, 1, 0] }, "pointLight": { "color": [1, 0, 0], "intensity": 5, "radius": 6 } }
        ]
    })");
    CHECK(engine->scene().loadFile(path.string().c_str()) == 2);
    std::filesystem::remove(path);
    CHECK(engine->scene().hasPointLight(engine->scene().find("Red")));
    CHECK(engine->scene().light(engine->scene().find("Sun")).intensity == doctest::Approx(0.4f));
    CHECK(engine->renderToImage({32, 18}).size() == 32u * 18u * 4u);
}

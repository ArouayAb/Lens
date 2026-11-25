#include <doctest/doctest.h>

#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <lens/engine/Assets.hpp>
#include <lens/engine/SceneLoader.hpp>
#include <lens/engine/ScriptRegistry.hpp>
#include <lens/engine/Renderer.hpp>
#include <lens/engine/Scene.hpp>
#include <lens/rhi/null/NullDevice.hpp>

using namespace Lens;
using namespace Lens::Engine;

namespace {
    const char* const sampleModel = LENS_RESOURCE_DIR "/models/sample.gltf";
}

TEST_CASE("entities carry components and can be found by name")
{
    Scene scene;
    const Entity player = scene.createEntity("Player", Transform{{1.0f, 2.0f, 3.0f}});
    const Entity tree = scene.createEntity("Tree");

    CHECK(scene.entityCount() == 2);
    CHECK(scene.find("Player") == player);
    CHECK(scene.find("Nobody") == NullEntity);
    CHECK(scene.get<Transform>(player).position == glm::vec3(1.0f, 2.0f, 3.0f));

    CHECK_FALSE(scene.has<MeshRenderer>(tree));
    scene.add<MeshRenderer>(tree, MeshRenderer{MeshHandle{0}, MaterialHandle{}});
    CHECK(scene.has<MeshRenderer>(tree));
    CHECK(scene.tryGet<CameraComponent>(tree) == nullptr);

    scene.destroyEntity(player);
    CHECK_FALSE(scene.valid(player));
    CHECK(scene.entityCount() == 1);
}

TEST_CASE("a transform converts to a matrix and back")
{
    const Transform original{{1.0f, -2.0f, 3.0f}, glm::angleAxis(0.7f, glm::normalize(glm::vec3(1.0f, 1.0f, 0.0f))), {2.0f, 3.0f, 4.0f}};
    const Transform back = Transform::fromMatrix(original.matrix());

    CHECK(back.position.x == doctest::Approx(1.0f));
    CHECK(back.position.y == doctest::Approx(-2.0f));
    CHECK(back.position.z == doctest::Approx(3.0f));
    CHECK(back.scale.x == doctest::Approx(2.0f));
    CHECK(back.scale.y == doctest::Approx(3.0f));
    CHECK(back.scale.z == doctest::Approx(4.0f));
    // A rotation and its negation are the same rotation, so compare through the dot product.
    CHECK(std::abs(glm::dot(back.rotation, original.rotation)) == doctest::Approx(1.0f));
}

TEST_CASE("a transform's forward direction follows its rotation")
{
    Transform transform;
    CHECK(transform.forward().z == doctest::Approx(-1.0f)); // cameras look down -Z by default

    transform.rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f)); // turn left
    CHECK(transform.forward().x == doctest::Approx(-1.0f));
    CHECK(transform.forward().z == doctest::Approx(0.0f).epsilon(0.0001));
}

TEST_CASE("destroying the active camera clears it")
{
    Scene scene;
    const Entity camera = scene.createEntity("Camera");
    scene.add<CameraComponent>(camera);
    scene.setActiveCamera(camera);
    CHECK(scene.activeCamera() == camera);

    scene.destroyEntity(camera);
    CHECK(scene.activeCamera() == NullEntity);
}

TEST_CASE("the sample glTF model imports with its meshes, materials and node transforms")
{
    Rhi::Null::NullDevice device;
    Assets assets(device);
    const size_t meshesBefore = assets.meshCount();
    const size_t materialsBefore = assets.materialCount();
    const Rhi::Null::NullStats before = device.stats();

    const Model model = assets.loadModel(sampleModel);

    REQUIRE(model.parts.size() == 2);
    CHECK(model.parts[0].name == "Crate");
    CHECK(model.parts[1].name == "Pyramid");
    CHECK(assets.meshCount() == meshesBefore + 2);
    CHECK(assets.materialCount() == materialsBefore + 2); // a textured and a plain one

    // The node transforms of the file are kept: the crate is translated, the pyramid translated and turned 30 degrees.
    CHECK(model.parts[0].transform[3].x == doctest::Approx(-1.5f));
    CHECK(model.parts[0].transform[3].y == doctest::Approx(0.5f));
    CHECK(model.parts[1].transform[3].x == doctest::Approx(1.5f));
    CHECK(model.parts[1].transform[0][0] == doctest::Approx(std::cos(glm::radians(30.0f))));

    // Two new textures: the 64x64 crate image from checker.png, and a 1x1 orange.
    CHECK(device.stats().textures == before.textures + 2);
    // The cube and the pyramid are each uploaded once, as a vertex buffer and an index buffer.
    CHECK(device.stats().buffers == before.buffers + 4);
}

TEST_CASE("instantiating a model places its parts relative to the root transform")
{
    Rhi::Null::NullDevice device;
    Assets assets(device);
    Scene scene;
    const Model model = assets.loadModel(sampleModel);

    const Transform root{{10.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f, 0.0f}, glm::vec3(2.0f)};
    const std::vector<Entity> entities = scene.instantiate(model, root);

    REQUIRE(entities.size() == 2);
    const Transform& crate = scene.get<Transform>(entities[0]);
    CHECK(crate.position.x == doctest::Approx(10.0f + 2.0f * -1.5f));
    CHECK(crate.position.y == doctest::Approx(2.0f * 0.5f));
    CHECK(crate.scale.x == doctest::Approx(2.0f));
    CHECK(scene.get<Name>(entities[0]).value == "Crate");
    CHECK(scene.has<MeshRenderer>(entities[0]));
    CHECK(scene.get<MeshRenderer>(entities[0]).mesh.valid());
}

TEST_CASE("a model is uploaded once however many times it is placed")
{
    Rhi::Null::NullDevice device;
    Assets assets(device);
    Scene scene;
    const Model model = assets.loadModel(sampleModel);
    const size_t buffers = device.stats().buffers;

    for (int i = 0; i < 5; ++i) {
        scene.instantiate(model, Transform{{static_cast<float>(i), 0.0f, 0.0f}});
    }

    CHECK(scene.entityCount() == 10);
    CHECK(device.stats().buffers == buffers); // nothing was uploaded again
}

TEST_CASE("importing a missing file reports which file it was")
{
    Rhi::Null::NullDevice device;
    Assets assets(device);
    CHECK_THROWS_WITH_AS(static_cast<void>(assets.loadModel("/definitely/not/there.gltf")),
                         doctest::Contains("there.gltf"), std::runtime_error);
}

TEST_CASE("asking for an asset that does not exist throws")
{
    Rhi::Null::NullDevice device;
    Assets assets(device);
    CHECK_THROWS_AS(static_cast<void>(assets.mesh(MeshHandle{})), std::out_of_range);
    CHECK_THROWS_AS(static_cast<void>(assets.material(MaterialHandle{99})), std::out_of_range);
    CHECK_NOTHROW(static_cast<void>(assets.material(assets.defaultMaterial())));
}

TEST_CASE("the renderer draws an imported model together with the demo scene")
{
    Rhi::Null::NullDevice device;
    auto target = device.createOffscreenTarget({640, 360});
    Assets assets(device);
    Scene scene;
    ScriptRegistry registry;
    registerBuiltinScripts(registry);
    loadScene(LENS_RESOURCE_DIR "/scenes/demo.json", scene, assets, registry);
    scene.instantiate(assets.loadModel(sampleModel));
    Renderer renderer(device, *target, assets);

    renderer.drawFrame(scene);

    const Rhi::Null::NullStats stats = device.stats();
    CHECK(stats.draws == 5);                      // three demo objects plus the model's two parts
    CHECK(stats.indices == 3u * 36u + 36u + 18u); // cubes, the crate and the pyramid
    CHECK(stats.bindGroupBinds >= 4);             // the frame group and each of the three materials at least once
}

TEST_CASE("entities without a mesh, or without a valid mesh handle, are not drawn")
{
    Rhi::Null::NullDevice device;
    auto target = device.createOffscreenTarget({64, 64});
    Assets assets(device);
    Scene scene;
    scene.createEntity("Empty marker");                                         // no MeshRenderer at all
    const Entity broken = scene.createEntity("Unset mesh");
    scene.add<MeshRenderer>(broken, MeshRenderer{});                            // invalid handle
    Renderer renderer(device, *target, assets);

    renderer.drawFrame(scene);
    CHECK(device.stats().draws == 0);
    CHECK(device.stats().frames == 1);
}

// Tests of the public API: the hierarchy. Entities with a parent: transforms relative to it, the world place, destroying a subtree, scene files. What
// that does to a picture is checked in real pictures (they skip where there is no GPU).
#include <doctest/doctest.h>

#include <filesystem>
#include <lens/lens.hpp>
#include <vector>
#include "fixtures/ApiHelpers.hpp"
#include "compare/Pixels.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    constexpr int size = 64;

    // A picture seen from (0, 0, 6) looking along -z (or through a camera that `setup` makes), with plain light values, on a real GPU. Empty without a GPU.
    template <typename Setup>
    std::vector<uint8_t> renderWith(Setup setup, bool withCamera = true)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.shadows = ShadowQuality::Off;
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        if (withCamera) {
            const EntityId camera = scene.create("Camera").setCamera();
            scene.transform(camera).position = {0.0f, 0.0f, 6.0f};
            scene.setActiveCamera(camera);
        }
        setup(*engine);
        REQUIRE(engine->beginFrame());
        return engine->renderToImage({size, size});
    }

    bool bright(const Pixel& pixel) { return pixel.g > 100; }
    bool dark(const Pixel& pixel) { return pixel.g < 40; }

    int brightPixels(const std::vector<uint8_t>& image)
    {
        int count = 0;
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) count += bright(pixelAt(image, size, x, y)) ? 1 : 0;
        }
        return count;
    }

} // namespace

TEST_CASE("a child follows its parent: the world place is the parent's place with the child's own on top")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const EntityId car = scene.create("Car");
    const EntityId wheel = scene.create("Wheel").setParent(car);
    scene.transform(car).position = {10.0f, 0.0f, 0.0f};
    scene.transform(car).rotation = Quat::angleAxis(Angle::degrees(90.0f), Vec3::unitY());
    scene.transform(wheel).position = {1.0f, 0.0f, 0.0f};

    CHECK(scene.parent(wheel) == car);
    CHECK(scene.children(car) == std::vector<EntityId>{wheel});
    CHECK(scene.worldTransform(wheel).position.x == doctest::Approx(10.0f).epsilon(1e-4).scale(1.0));
    CHECK(scene.worldTransform(wheel).position.z == doctest::Approx(-1.0f));

    scene.transform(car).position = {20.0f, 0.0f, 0.0f}; // the car drives off, and the wheel goes with it
    CHECK(scene.worldTransform(wheel).position.x == doctest::Approx(20.0f).epsilon(1e-4).scale(1.0));
}

TEST_CASE("setParent keeps the world place unless told otherwise, and says no to a loop")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const EntityId player = scene.create("Player");
    const EntityId coin = scene.create("Coin");
    scene.transform(player).position = {3.0f, 0.0f, 0.0f};
    scene.transform(coin).position = {5.0f, 0.0f, 0.0f};

    CHECK(scene.setParent(coin, player));
    CHECK(scene.worldTransform(coin).position.x == doctest::Approx(5.0f)); // still where it was
    CHECK(scene.transform(coin).position.x == doctest::Approx(2.0f));

    CHECK(scene.setParent(coin, player, false) == true); // the same parent: nothing happens
    scene.setParent(coin, NullEntityId, false);          // out again, with its numbers: it is at 2 in the world now
    CHECK(scene.worldTransform(coin).position.x == doctest::Approx(2.0f));
    scene.setParent(coin, player, false);                // under the player with the numbers kept: 3 + 2
    CHECK(scene.worldTransform(coin).position.x == doctest::Approx(5.0f));

    CHECK_FALSE(scene.setParent(player, coin));
    CHECK_FALSE(std::string(lastError()).empty());
}

TEST_CASE("destroying a parent destroys its children, and an entity that destroys itself later takes its children with it")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const EntityId parent = scene.create("Parent");
    const EntityId child = scene.create("Child").setParent(parent);
    const EntityId grandchild = scene.create("Grandchild").setParent(child);
    const EntityId bystander = scene.create("Bystander");

    scene.destroy(parent);
    CHECK_FALSE(scene.exists(child));
    CHECK_FALSE(scene.exists(grandchild));
    CHECK(scene.exists(bystander));

    const EntityId again = scene.create("Again");
    const EntityId below = scene.create("Below").setParent(again);
    scene.destroyLater(again);
    CHECK(scene.exists(below)); // not yet
    CHECK(engine->beginFrame());
    CHECK(engine->beginFrame()); // the removal happens when the frame has run
    CHECK_FALSE(scene.exists(below));
}

TEST_CASE("a scene file can hang an entity under another, and the demo model has one root")
{
    auto engine = makeNullEngine();
    const auto path = writeScene("lens_api_hierarchy.json", R"({
        "entities": [
            { "name": "Rig", "transform": { "position": [0, 0, 5] } },
            { "name": "Child", "parent": "Rig", "transform": { "position": [1, 0, 0] } }
        ]
    })");
    CHECK(engine->scene().loadFile(path.string().c_str()) == 2);
    std::filesystem::remove(path);
    const EntityId child = engine->scene().find("Child");
    CHECK(engine->scene().parent(child) == engine->scene().find("Rig"));
    CHECK(engine->scene().worldTransform(child).position.z == doctest::Approx(5.0f));

    const ModelHandle model = engine->assets().loadModel(sampleModel);
    REQUIRE(model.valid());
    const std::vector<EntityId> entities = engine->scene().instantiate(engine->assets(), model, Transform{}, "Sample");
    REQUIRE(entities.size() == engine->assets().modelEntityCount(model));
    CHECK(std::string(engine->scene().name(entities[0])) == "Sample");
    CHECK(engine->scene().parent(entities[0]) == NullEntityId);
    for (size_t i = 1; i < entities.size(); ++i) CHECK(engine->scene().parent(entities[i]) == entities[0]);
}

TEST_CASE("in a picture a child is drawn where its parent puts it")
{
    // A parent 1.5 to the right, and its cube 1.5 to the left of that: the cube is in the middle of the picture. Without the hierarchy it would be
    // at the left, where its own numbers say.
    const auto picture = renderWith([](Engine& engine) {
        Scene& scene = engine.scene();
        const EntityId rig = scene.create("Rig");
        scene.transform(rig).position = {1.5f, 0.0f, 0.0f};
        const EntityId cube = scene.create("Cube").setMesh(engine.assets().cube()).setParent(rig, false);
        scene.transform(cube).position = {-1.5f, 0.0f, 0.0f};
    });
    if (picture.empty()) return;
    CHECK(bright(pixelAt(picture, size, size / 2, size / 2)));
    CHECK(dark(pixelAt(picture, size, 15, size / 2)));  // where the cube would be without the parent
    CHECK(dark(pixelAt(picture, size, 49, size / 2)));  // and where the rig is
}

TEST_CASE("in a picture a child is as big as its parent's scale makes it, and turns with it")
{
    const auto small = renderWith([](Engine& engine) { engine.scene().create("Cube").setMesh(engine.assets().cube()); });
    if (small.empty()) return;
    const auto big = renderWith([](Engine& engine) {
        Scene& scene = engine.scene();
        const EntityId rig = scene.create("Rig");
        scene.transform(rig).scale = Vec3{2.0f};
        scene.create("Cube").setMesh(engine.assets().cube()).setParent(rig, false);
    });
    CHECK(brightPixels(big) > brightPixels(small) * 3); // twice as wide and as high: about four times the pixels

    // A long box turned a quarter by its parent lies the other way: tall instead of wide.
    const auto lying = renderWith([](Engine& engine) {
        Scene& scene = engine.scene();
        const EntityId cube = scene.create("Beam").setMesh(engine.assets().cube());
        scene.transform(cube).scale = {4.0f, 0.5f, 0.5f};
    });
    const auto standing = renderWith([](Engine& engine) {
        Scene& scene = engine.scene();
        const EntityId rig = scene.create("Rig");
        scene.transform(rig).rotation = Quat::angleAxis(Angle::degrees(90.0f), Vec3::unitZ());
        const EntityId beam = scene.create("Beam").setMesh(engine.assets().cube()).setParent(rig, false);
        scene.transform(beam).scale = {4.0f, 0.5f, 0.5f};
    });
    CHECK(bright(pixelAt(lying, size, 8, size / 2)));      // wide: bright far to the left...
    CHECK(dark(pixelAt(lying, size, size / 2, 8)));        // ...and dark far above
    CHECK(dark(pixelAt(standing, size, 8, size / 2)));
    CHECK(bright(pixelAt(standing, size, size / 2, 8)));
}

TEST_CASE("in a picture the camera looks from where its parent puts it")
{
    // The camera is at the origin of its rig, which is 6 in front of a cube at the origin. Without the hierarchy the camera would be inside the cube.
    const auto picture = renderWith(
            [](Engine& engine) {
                Scene& scene = engine.scene();
                scene.create("Cube").setMesh(engine.assets().cube());
                const EntityId rig = scene.create("Rig");
                scene.transform(rig).position = {0.0f, 0.0f, 6.0f};
                const EntityId camera = scene.create("Camera").setCamera().setParent(rig, false);
                scene.setActiveCamera(camera);
            },
            false);
    if (picture.empty()) return;
    CHECK(bright(pixelAt(picture, size, size / 2, size / 2)));
}

// Tests of sceneCamera: the camera the scene draws from, in the world, or the default camera when the scene has none.
#include <doctest/doctest.h>

#include "fixtures/NullWorld.hpp"
#include "engine/frame/SceneCamera.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

TEST_CASE("a scene with no camera gives the default camera")
{
    World world;
    const Camera camera = sceneCamera(world.scene);
    const Camera fallback;
    CHECK(camera.position == fallback.position);
    CHECK(camera.target == fallback.target);
}

TEST_CASE("the active camera gives its place, what it looks at along its own forward, its up and its settings")
{
    World world;
    const EntityId entity = world.scene.createEntity("Camera");
    world.scene.setCamera(entity, CameraSettings{Angle::degrees(70.0f), 0.5f, 200.0f});
    world.scene.transform(entity).position = {1, 2, 3};
    world.scene.setActiveCamera(entity);
    const Camera camera = sceneCamera(world.scene);
    CHECK(camera.position == Vec3{1, 2, 3});
    CHECK(camera.target.z == doctest::Approx(2.0f)); // one metre along -z from the place
    CHECK(camera.fovY.degrees() == doctest::Approx(70.0f));
    CHECK(camera.nearPlane == 0.5f);
    CHECK(camera.farPlane == 200.0f);
}

TEST_CASE("a camera that hangs from another entity is seen in the world")
{
    World world;
    const EntityId rig = world.scene.createEntity("Rig");
    world.scene.transform(rig).position = {10, 0, 0};
    const EntityId entity = world.scene.createEntity("Camera");
    world.scene.setCamera(entity, CameraSettings{});
    world.scene.setParent(entity, rig, false);
    world.scene.transform(entity).position = {0, 1, 0};
    world.scene.setActiveCamera(entity);
    CHECK(sceneCamera(world.scene).position == Vec3{10, 1, 0});
}

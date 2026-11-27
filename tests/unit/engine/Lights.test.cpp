// Tests of Lights: collecting the lights of a scene for the shader.
#include <doctest/doctest.h>

#include <algorithm>
#include <vector>

#include "engine/AssetsImpl.hpp"
#include "engine/EntitySystem.hpp"
#include "rhi/null/NullDevice.hpp"
#include "SceneHelpers.hpp"
#include "engine/Lights.hpp"
#include "util/AllocationCounter.hpp"

using namespace Lens;
using namespace Lens::Internal;
using namespace LensTest;

TEST_CASE("a scene without lights is lit by the default sun and the default ambient light")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    EntityTypeRegistry registry;
    SceneImpl scene(assets, registry);

    const FrameLights lights = gatherLights(scene, Vec3{0.0f, 0.0f, 0.0f});
    CHECK(lights.pointLightCount == 0);
    CHECK(length(lights.lightDirection.xyz()) == doctest::Approx(1.0f));
    CHECK(lights.lightDirection.y < 0.0f);                       // it shines downwards
    CHECK(lights.lightColor.x == doctest::Approx(0.75f));         // white at the default intensity
    CHECK(lights.lightColor.y == doctest::Approx(0.75f));
    CHECK(lights.ambient.x == doctest::Approx(0.25f));            // 0.25 + 0.75 is the full brightness of the old fixed lighting
}

TEST_CASE("the directional light and the ambient light of the scene are what the shader gets")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    EntityTypeRegistry registry;
    SceneImpl scene(assets, registry);

    const EntityId sun = scene.createEntity("Sun");
    scene.setLight(sun, DirectionalLight{{0.0f, -2.0f, 0.0f}, Color{1.0f, 0.5f, 0.25f}, 2.0f});
    scene.setAmbient({0.1f, 0.2f, 0.3f});

    const FrameLights lights = gatherLights(scene, Vec3{0.0f, 0.0f, 0.0f});
    CHECK(lights.lightDirection.y == doctest::Approx(-1.0f));    // normalized
    CHECK(lights.lightColor.x == doctest::Approx(2.0f));         // colour times intensity
    CHECK(lights.lightColor.y == doctest::Approx(1.0f));
    CHECK(lights.lightColor.z == doctest::Approx(0.5f));
    CHECK(lights.ambient.z == doctest::Approx(0.3f));
}

TEST_CASE("point lights are collected with their position, reach and colour times intensity")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    EntityTypeRegistry registry;
    SceneImpl scene(assets, registry);
    addPointLight(scene, {1.0f, 2.0f, 3.0f}, PointLight{Color{1.0f, 0.5f, 0.0f}, 3.0f, 7.0f});

    const FrameLights lights = gatherLights(scene, Vec3{0.0f, 0.0f, 0.0f});
    REQUIRE(lights.pointLightCount == 1);
    const GpuPointLight& lamp = lights.pointLights[0];
    CHECK(lamp.positionRadius.x == doctest::Approx(1.0f));
    CHECK(lamp.positionRadius.y == doctest::Approx(2.0f));
    CHECK(lamp.positionRadius.z == doctest::Approx(3.0f));
    CHECK(lamp.positionRadius.w == doctest::Approx(7.0f));        // the reach
    CHECK(lamp.colorIntensity.x == doctest::Approx(3.0f));        // 1.0 * 3
    CHECK(lamp.colorIntensity.y == doctest::Approx(1.5f));        // 0.5 * 3
    CHECK(lamp.colorIntensity.z == doctest::Approx(0.0f));
}

TEST_CASE("lights that change nothing are left out")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    EntityTypeRegistry registry;
    SceneImpl scene(assets, registry);
    addPointLight(scene, {0, 0, 0}, PointLight{Color{1, 1, 1}, 0.0f, 5.0f});   // no brightness
    addPointLight(scene, {1, 0, 0}, PointLight{Color{1, 1, 1}, 5.0f, 0.0f});   // no reach
    addPointLight(scene, {2, 0, 0}, PointLight{Color{1, 1, 1}, -1.0f, 5.0f});  // negative
    CHECK(gatherLights(scene, Vec3{0, 0, 0}).pointLightCount == 0);
    addPointLight(scene, {3, 0, 0}, PointLight{Color{1, 1, 1}, 1.0f, 5.0f});
    CHECK(gatherLights(scene, Vec3{0, 0, 0}).pointLightCount == 1);
}

TEST_CASE("only the point lights nearest to the camera are used, nearest first, and the choice is stable")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    EntityTypeRegistry registry;
    SceneImpl scene(assets, registry);

    // A few more lights than there is room for, in a row at x = 0, 1, 2 ... The camera is at x = 0: the nearest ones are the first x.
    constexpr int lightCount = static_cast<int>(maxPointLights) + 4;
    for (int i = lightCount - 1; i >= 0; --i) { // created in reverse, so creation order is not distance order
        addPointLight(scene, {static_cast<float>(i), 0.0f, 0.0f}, PointLight{Color{1, 1, 1}, 1.0f, 100.0f});
    }
    const FrameLights lights = gatherLights(scene, Vec3{0.0f, 0.0f, 0.0f});
    REQUIRE(lights.pointLightCount == maxPointLights);
    for (uint32_t i = 0; i < maxPointLights; ++i) {
        CHECK(lights.pointLights[i].positionRadius.x == doctest::Approx(static_cast<float>(i)));
    }

    // From the other end the nearest ones are the other ones.
    const FrameLights other = gatherLights(scene, Vec3{1000.0f, 0.0f, 0.0f});
    CHECK(other.pointLights[0].positionRadius.x == doctest::Approx(static_cast<float>(lightCount - 1)));
    CHECK(other.pointLights[maxPointLights - 1].positionRadius.x == doctest::Approx(static_cast<float>(lightCount - static_cast<int>(maxPointLights))));

    // Two lights at the same distance: always the same order (by entity).
    Rhi::Null::NullDevice device2;
    AssetsImpl assets2(device2);
    SceneImpl twins(assets2, registry);
    addPointLight(twins, {5.0f, 0.0f, 0.0f}, PointLight{Color{1, 0, 0}, 1.0f, 10.0f});
    addPointLight(twins, {-5.0f, 0.0f, 0.0f}, PointLight{Color{0, 0, 1}, 1.0f, 10.0f});
    const FrameLights a = gatherLights(twins, Vec3{0, 0, 0});
    const FrameLights b = gatherLights(twins, Vec3{0, 0, 0});
    CHECK(a.pointLights[0].colorIntensity.x == doctest::Approx(1.0f)); // the first entity (red) first
    CHECK(a.pointLights[0].colorIntensity.x == b.pointLights[0].colorIntensity.x);
}

TEST_CASE("a point light under a parent shines from where it is in the world")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    EntityTypeRegistry registry;
    SceneImpl scene(assets, registry);
    const EntityId rig = scene.createEntity("Rig");
    scene.transform(rig).position = {10.0f, 0.0f, 0.0f};
    scene.transform(rig).scale = Vec3{2.0f};
    const EntityId lamp = addPointLight(scene, {1.0f, 1.0f, 0.0f}, PointLight{});
    scene.setParent(lamp, rig, false);

    const FrameLights lights = gatherLights(scene, Vec3{0.0f, 0.0f, 0.0f});
    REQUIRE(lights.pointLightCount == 1);
    CHECK(lights.pointLights[0].positionRadius.x == doctest::Approx(12.0f)); // 10 + 2 * 1
    CHECK(lights.pointLights[0].positionRadius.y == doctest::Approx(2.0f));
}

TEST_CASE("with a thousand lights the nearest ones that there is room for are chosen and put in order, the same as by sorting all of them")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    EntityTypeRegistry registry;
    SceneImpl scene(assets, registry);
    // A thousand lights on a line, in an order that is not the order of their distance, with some at the same distance.
    std::vector<float> xs;
    for (int i = 0; i < 1000; ++i) xs.push_back(static_cast<float>((i * 37) % 500) * 0.5f); // 0 to 249.5, each twice or more
    for (const float x : xs) addPointLight(scene, {x, 0.0f, 0.0f}, PointLight{Color{1, 1, 1}, 1.0f, 10.0f});

    const FrameLights lights = gatherLights(scene, Vec3{0.0f, 0.0f, 0.0f});
    REQUIRE(lights.pointLightCount == maxPointLights);
    std::vector<float> nearest = xs;
    std::sort(nearest.begin(), nearest.end());
    for (size_t i = 0; i < maxPointLights; ++i) CHECK(lights.pointLights[i].positionRadius.x == doctest::Approx(nearest[i])); // in order, from the nearest
    // The ties are broken by entity, so the answer does not depend on how the nearest were picked: the same again.
    const FrameLights again = gatherLights(scene, Vec3{0.0f, 0.0f, 0.0f});
    for (size_t i = 0; i < maxPointLights; ++i) CHECK(lights.pointLights[i].positionRadius.x == again.pointLights[i].positionRadius.x);
}

TEST_CASE("fewer lights than there is room for are all there, in order, and a scratch list that is given is used and kept")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    EntityTypeRegistry registry;
    SceneImpl scene(assets, registry);
    addPointLight(scene, {9.0f, 0.0f, 0.0f}, PointLight{});
    addPointLight(scene, {3.0f, 0.0f, 0.0f}, PointLight{});
    addPointLight(scene, {6.0f, 0.0f, 0.0f}, PointLight{});

    std::vector<LightCandidate> scratch;
    const FrameLights lights = gatherLights(scene, Vec3{0.0f, 0.0f, 0.0f}, scratch);
    REQUIRE(lights.pointLightCount == 3);
    CHECK(lights.pointLights[0].positionRadius.x == doctest::Approx(3.0f));
    CHECK(lights.pointLights[1].positionRadius.x == doctest::Approx(6.0f));
    CHECK(lights.pointLights[2].positionRadius.x == doctest::Approx(9.0f));
    CHECK(scratch.capacity() >= 3); // the room is kept

#if LENS_COUNT_ALLOCATIONS
    const AllocationTotals before = allocationTotals();
    const FrameLights again = gatherLights(scene, Vec3{0.0f, 0.0f, 0.0f}, scratch);
    const AllocationTotals after = allocationTotals();
    CHECK(after.allocations == before.allocations); // the second time allocates nothing
    CHECK(again.pointLightCount == 3);
#endif
}

// Tests of the public API: spot lights. The part and the scene file, and the pictures on a real GPU (they skip where there is none).
#include <doctest/doctest.h>

#include <cmath>
#include <filesystem>
#include <string>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

TEST_CASE("an entity can have a spot light: set, read back, changed and removed, and the setter chains")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const EntityId torch = scene.create("Torch");
    CHECK_FALSE(scene.hasSpotLight(torch));
    SpotLight light;
    light.intensity = 20.0f;
    light.innerAngle = 10.0f;
    light.outerAngle = 25.0f;
    scene.setSpotLight(torch, light);
    REQUIRE(scene.hasSpotLight(torch));
    CHECK(scene.spotLight(torch) == light);
    CHECK(scene.component<SpotLight>(torch) != nullptr);
    scene.remove<SpotLight>(torch);
    CHECK_FALSE(scene.hasSpotLight(torch));
    CHECK(scene.hasSpotLight(scene.create("Chained").setSpotLight(light).entity()));
    CHECK(SpotLight{}.innerAngle < SpotLight{}.outerAngle);
}

TEST_CASE("a scene file can give an entity a spot light, and says what is wrong with one that is not right")
{
    auto engine = makeNullEngine();
    const auto path = writeScene("lens_api_spot.json", R"({ "entities": [ { "name": "Torch", "spotLight": { "color": [1, 0.8, 0.5], "intensity": 12, "radius": 20, "innerAngle": 15, "outerAngle": 30 } } ] })");
    REQUIRE(engine->scene().loadFile(path.string().c_str()) == 1);
    std::filesystem::remove(path);
    const SpotLight light = engine->scene().spotLight(engine->scene().find("Torch"));
    CHECK(light.intensity == 12.0f);
    CHECK(light.radius == 20.0f);
    CHECK(light.innerAngle == 15.0f);
    CHECK(light.outerAngle == 30.0f);

    for (const char* bad : {R"({ "radius": 0 })", R"({ "outerAngle": 0 })", R"({ "outerAngle": 120 })", R"({ "innerAngle": 40, "outerAngle": 30 })", R"({ "intensity": -1 })", R"({ "color": "red" })"}) {
        const auto broken = writeScene("lens_api_spot_broken.json", std::string(R"({ "entities": [ { "name": "Bad", "spotLight": )") + bad + " } ] }");
        INFO(bad);
        CHECK(engine->scene().loadFile(broken.string().c_str()) == -1);
        CHECK(std::string(lastError()).find("spotLight") != std::string::npos);
        std::filesystem::remove(broken);
    }
}

namespace {

    constexpr int width = 160;
    constexpr int height = 90;

    // A floor seen from above, a spot light 4 metres over its middle looking straight down: a disc of light on the floor, its size the cone's.
    std::vector<uint8_t> render(const SpotLight& light, bool pointDown = true, bool lightCulling = true, bool twoLights = false)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.environment = false;
        config.settings.graphics.msaa = 1;
        config.settings.graphics.shadows = ShadowQuality::Off;
        config.settings.graphics.lightCulling = lightCulling;
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        scene.setAmbient({0.0f, 0.0f, 0.0f});
        const Vec3 normal{0.0f, 1.0f, 0.0f};
        MeshData floor;
        constexpr float half = 30.0f;
        floor.vertices = {{{-half, 0.0f, half}, normal, {0.0f, 1.0f}}, {{half, 0.0f, half}, normal, {1.0f, 1.0f}}, {{half, 0.0f, -half}, normal, {1.0f, 0.0f}}, {{-half, 0.0f, -half}, normal, {0.0f, 0.0f}}};
        floor.indices = {0, 1, 2, 0, 2, 3};
        scene.create("Floor").setMesh(engine->assets().createMesh(floor));
        const EntityId lamp = scene.create("Lamp").setSpotLight(light);
        scene.transform(lamp).position = {0.0f, 4.0f, 0.0f};
        scene.transform(lamp).rotation = pointDown ? Quat::angleAxis(Angle::degrees(-90.0f), Vec3::unitX()) : Quat::angleAxis(Angle::degrees(90.0f), Vec3::unitX());
        if (twoLights) {
            SpotLight second = light;
            second.color = {0.2f, 0.2f, 1.0f};
            const EntityId other = scene.create("Other").setSpotLight(second);
            scene.transform(other).position = {3.0f, 4.0f, 0.0f};
            scene.transform(other).rotation = scene.transform(lamp).rotation;
        }
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(60.0f), .nearPlane = 0.2f, .farPlane = 60.0f});
        scene.transform(camera).position = {0.0f, 9.0f, 0.0f};
        scene.transform(camera).rotation = Quat::lookRotation({0.0f, -1.0f, -0.001f});
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = {0.0f, -1.0f, 0.0f}, .intensity = 0.0f});
        return engine->renderToImage({width, height});
    }

    int green(const std::vector<uint8_t>& p, int x, int y) { return p[(static_cast<size_t>(y) * width + static_cast<size_t>(x)) * 4 + 1]; }

    // How many pixels are lit (brighter than a little).
    size_t lit(const std::vector<uint8_t>& p)
    {
        size_t count = 0;
        for (size_t i = 0; i + 3 < p.size(); i += 4) count += p[i + 1] > 12 ? 1 : 0;
        return count;
    }

    size_t differing(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
    {
        size_t count = 0;
        for (size_t i = 0; i < a.size(); ++i) count += a[i] != b[i] ? 1 : 0;
        return count;
    }

} // namespace

TEST_CASE("a spot light lights a disc of the floor under it and not the rest, brightest in the middle")
{
    SpotLight light;
    light.radius = 30.0f;
    light.innerAngle = 15.0f;
    light.outerAngle = 30.0f;
    const std::vector<uint8_t> picture = render(light);
    if (picture.empty()) return; // no GPU
    CHECK(green(picture, width / 2, height / 2) > 60);               // the middle of the disc
    CHECK(green(picture, 2, 2) == 0);                                // the far corner: outside the cone
    CHECK(green(picture, width - 3, height - 3) == 0);
    CHECK(green(picture, width / 2, height / 2) >= green(picture, width / 2 + 10, height / 2)); // not brighter toward the edge
    const size_t area = lit(picture);
    CHECK(area > 400);
    CHECK(area < static_cast<size_t>(width * height) / 2);
}

TEST_CASE("a wider cone lights more of the floor, a longer reach more of the cone, and a light that points up lights none")
{
    SpotLight narrow;
    narrow.radius = 30.0f;
    narrow.innerAngle = 5.0f;
    narrow.outerAngle = 15.0f;
    SpotLight wide = narrow;
    wide.innerAngle = 20.0f;
    wide.outerAngle = 45.0f;
    const std::vector<uint8_t> small = render(narrow);
    if (small.empty()) return; // no GPU
    CHECK(lit(render(wide)) > lit(small) * 2);

    SpotLight shortReach = wide;
    shortReach.radius = 4.5f; // the floor is 4 metres under it: only the middle is in reach
    CHECK(lit(render(shortReach)) < lit(render(wide)));
    CHECK(lit(render(shortReach)) > 0);

    CHECK(lit(render(wide, false)) == 0); // pointing up: the floor is behind it
}

TEST_CASE("the tiles do not change a spot light's picture, and two spot lights add up")
{
    SpotLight light;
    light.radius = 30.0f;
    const std::vector<uint8_t> tiled = render(light, true, true);
    if (tiled.empty()) return; // no GPU
    CHECK(differing(tiled, render(light, true, false)) == 0);
    CHECK(differing(render(light, true, true, true), render(light, true, false, true)) == 0);
    CHECK(lit(render(light, true, true, true)) > lit(tiled)); // the second light lights a disc of its own
}

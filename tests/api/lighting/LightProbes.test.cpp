// Tests of the public API: light probes. The part, the scene file, the bake, and the pictures on a real GPU (they skip where there is none).
#include <doctest/doctest.h>

#include <cmath>
#include <filesystem>
#include <string>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

TEST_CASE("an entity can have a light probe volume: set, read back, changed and removed, and the setter chains")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const EntityId room = scene.create("Room");
    CHECK_FALSE(scene.hasLightProbeVolume(room));
    LightProbeVolume volume;
    volume.size = {12.0f, 4.0f, 8.0f};
    volume.countX = 4;
    volume.countY = 2;
    volume.countZ = 3;
    volume.intensity = 0.7f;
    scene.setLightProbeVolume(room, volume);
    REQUIRE(scene.hasLightProbeVolume(room));
    CHECK(scene.lightProbeVolume(room) == volume);
    scene.remove<LightProbeVolume>(room);
    CHECK_FALSE(scene.hasLightProbeVolume(room));
    CHECK(scene.hasLightProbeVolume(scene.create("Chained").setLightProbeVolume(volume).entity()));
}

TEST_CASE("a scene file can give an entity a light probe volume, and says what is wrong with one that is not right")
{
    auto engine = makeNullEngine();
    const auto path = writeScene("lens_api_probes.json", R"({ "entities": [ { "name": "Room", "lightProbeVolume": { "size": [12, 4, 8], "count": [4, 2, 3], "intensity": 0.5 } } ] })");
    REQUIRE(engine->scene().loadFile(path.string().c_str()) == 1);
    std::filesystem::remove(path);
    const LightProbeVolume volume = engine->scene().lightProbeVolume(engine->scene().find("Room"));
    CHECK(volume.size.x == 12.0f);
    CHECK(volume.countX == 4);
    CHECK(volume.countZ == 3);
    CHECK(volume.intensity == 0.5f);

    for (const char* bad : {R"("big")", R"({ "size": [0, 1, 1] })", R"({ "count": [1, 2, 2] })", R"({ "count": [2, 2] })", R"({ "count": [17, 17, 17] })", R"({ "intensity": -1 })"}) {
        const auto broken = writeScene("lens_api_probes_broken.json", std::string(R"({ "entities": [ { "name": "Bad", "lightProbeVolume": )") + bad + " } ] }");
        INFO(bad);
        CHECK(engine->scene().loadFile(broken.string().c_str()) == -1);
        CHECK(std::string(lastError()).find("lightProbeVolume") != std::string::npos);
        std::filesystem::remove(broken);
    }
}

TEST_CASE("baking without a volume makes nothing, a volume that cannot be baked says why, and a good one is counted and can be cleared")
{
    auto engine = makeNullEngine();
    CHECK(engine->bakeLightProbes() == 0);
    CHECK(engine->lightProbeCount() == 0);

    LightProbeVolume bad;
    bad.countX = 1;
    engine->scene().create("Bad").setLightProbeVolume(bad);
    CHECK(engine->bakeLightProbes() == 0);
    CHECK(std::string(lastError()).find("Bad") != std::string::npos);
    CHECK(std::string(lastError()).find("cannot be baked") != std::string::npos);

    auto other = makeNullEngine();
    LightProbeVolume good;
    good.countX = 3;
    good.countY = 2;
    good.countZ = 2;
    other->scene().create("Good").setLightProbeVolume(good);
    CHECK(other->bakeLightProbes() == 12);
    CHECK(other->lightProbeCount() == 12);
    CHECK(other->bakeLightProbes(2) == 12);   // again, with a second bounce: the same count
    CHECK(other->bakeLightProbes(99) == 12);  // a number of bounces that makes no sense is the most
    other->clearLightProbes();
    CHECK(other->lightProbeCount() == 0);
}

namespace {

    constexpr int width = 160;
    constexpr int height = 90;

    struct Options {
        bool probes{true};
        float intensity{1.0f};
        int bounces{1};
        bool sun{false};
        bool moveVolume{false};
    };

    // A white floor and a red lamp wall (an emissive red surface) at the right side, nothing else lights the scene: no sun, no ambient light. The floor next to the wall can only be lit by the probes.
    std::vector<uint8_t> render(const Options& options, size_t* baked = nullptr)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.environment = false;
        config.settings.graphics.msaa = 1;
        config.settings.graphics.shadows = ShadowQuality::Off;
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        scene.setAmbient({0.0f, 0.0f, 0.0f});
        MaterialDesc white;
        white.baseColor = {0.8f, 0.8f, 0.8f, 1.0f};
        white.roughness = 1.0f;
        const MaterialHandle whiteMaterial = engine->assets().createMaterial(white, "white");
        const Vec3 normal{0.0f, 1.0f, 0.0f};
        MeshData floor;
        constexpr float half = 30.0f;
        floor.vertices = {{{-half, 0.0f, half}, normal, {0.0f, 1.0f}}, {{half, 0.0f, half}, normal, {1.0f, 1.0f}}, {{half, 0.0f, -half}, normal, {1.0f, 0.0f}}, {{-half, 0.0f, -half}, normal, {0.0f, 0.0f}}};
        floor.indices = {0, 1, 2, 0, 2, 3};
        scene.create("Floor").setMesh(engine->assets().createMesh(floor), whiteMaterial);
        // A white block: its side looks across the floor, so what the floor got from the first bounce is what its side gets from the second.
        const EntityId block = scene.create("Block").setMesh(engine->assets().cube(), whiteMaterial);
        scene.transform(block).position = {-4.0f, 1.0f, 0.0f};
        scene.transform(block).scale = {2.0f, 2.0f, 2.0f};
        MaterialDesc lamp;
        lamp.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
        lamp.emissive = {4.0f, 0.1f, 0.1f, 1.0f};
        const EntityId wall = scene.create("Wall").setMesh(engine->assets().cube(), engine->assets().createMaterial(lamp, "lamp"));
        scene.transform(wall).position = {5.0f, 2.0f, 0.0f};
        scene.transform(wall).scale = {0.5f, 4.0f, 10.0f};
        if (options.sun) scene.create("Sun").setLight({.direction = {0.3f, -1.0f, 0.2f}, .intensity = 0.4f}); // dim: a floor that saturates shows no more light
        else scene.create("Sun").setLight({.direction = {0.0f, -1.0f, 0.0f}, .intensity = 0.0f});
        LightProbeVolume volume;
        volume.size = {12.0f, 4.0f, 12.0f};
        volume.countX = 7;
        volume.countY = 3;
        volume.countZ = 7;
        volume.intensity = options.intensity;
        const EntityId room = scene.create("Room").setLightProbeVolume(volume);
        scene.transform(room).position = {0.0f, 2.0f, 0.0f};
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(60.0f), .nearPlane = 0.2f, .farPlane = 60.0f});
        scene.transform(camera).position = {0.0f, 9.0f, 0.0f};
        scene.transform(camera).rotation = Quat::lookRotation({0.0f, -1.0f, -0.001f});
        scene.setActiveCamera(camera);
        if (options.probes) {
            const size_t count = engine->bakeLightProbes(options.bounces);
            if (baked != nullptr) *baked = count;
        }
        if (options.moveVolume) scene.transform(room).position = {0.5f, 2.0f, 0.0f};
        return engine->renderToImage({width, height});
    }

    int channel(const std::vector<uint8_t>& p, int x, int y, size_t c) { return p[(static_cast<size_t>(y) * width + static_cast<size_t>(x)) * 4 + c]; }

    long total(const std::vector<uint8_t>& p, size_t c)
    {
        long sum = 0;
        for (size_t i = 0; i + 3 < p.size(); i += 4) sum += p[i + c];
        return sum;
    }

    size_t differing(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
    {
        size_t count = 0;
        for (size_t i = 0; i < a.size(); ++i) count += a[i] != b[i] ? 1 : 0;
        return count;
    }

} // namespace

TEST_CASE("without probes the floor beside the lamp wall is black, and with them it is lit red by what the wall gives")
{
    const std::vector<uint8_t> without = render({false});
    if (without.empty()) return; // no GPU
    size_t baked = 0;
    const std::vector<uint8_t> with = render({true}, &baked);
    CHECK(baked == 7u * 3u * 7u);
    // The wall is at the right of the picture (x = 5 metres): the floor a little left of it.
    const int y = height / 2;
    int redNearWall = 0, redFar = 0;
    for (int x = width * 5 / 8; x < width * 7 / 8; ++x) redNearWall = std::max(redNearWall, channel(with, x, y, 0));
    for (int x = 0; x < width / 8; ++x) redFar = std::max(redFar, channel(with, x, y, 0));
    CHECK(total(without, 0) < total(with, 0) - 3000);                 // the probes added light
    CHECK(redNearWall > 25);
    CHECK(redNearWall > redFar);                                      // more near the wall than far from it
    // The light is the wall's: red, with very little green or blue (the floor is white, so what it reflects keeps the colour of the light).
    CHECK(total(with, 0) > total(with, 1) * 3);
}

TEST_CASE("intensity 0 and a volume that moved after the bake both give the picture without probes, and a smaller intensity gives less")
{
    const std::vector<uint8_t> without = render({false});
    if (without.empty()) return; // no GPU
    CHECK(differing(render({true, 0.0f}), without) == 0);
    CHECK(differing(render({true, 1.0f, 1, false, true}), without) == 0); // moved: out of date, not used
    const long full = total(render({true, 1.0f}), 0);
    const long half = total(render({true, 0.5f}), 0);
    CHECK(half < full);
    CHECK(half > total(without, 0));
}

TEST_CASE("a second bounce lights more: what the first bounce lit is seen by the second")
{
    const std::vector<uint8_t> one = render({true, 1.0f, 1, true});
    if (one.empty()) return; // no GPU
    const std::vector<uint8_t> two = render({true, 1.0f, 2, true});
    CHECK(total(two, 0) > total(one, 0));
}

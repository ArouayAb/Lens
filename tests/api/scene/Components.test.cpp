// Tests of the public API: Components. Written as a user of Lens would write them: public headers and the shared library only.
#include <doctest/doctest.h>

#include <cmath>
#include <string>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {


    // Draws a white floor seen from straight above (the centre of the picture is the point below the camera) with a sun that shines
    // straight down, and returns the pixels. `lights` adds lamps (their positions are relative to the point below the camera).
    // Empty without a GPU.
    template<typename AddLights>
    std::vector<uint8_t> renderLitFloor(float sunIntensity, const Color& ambient, AddLights&& lights)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear; // these tests compare exact light values, which a curve would change
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();

        constexpr float half = 20.0f;
        const Vec3 up{0.0f, 1.0f, 0.0f};
        MeshData quad;
        quad.vertices = {{{-half, 0.0f, half}, up, {0.0f, 1.0f}}, {{half, 0.0f, half}, up, {1.0f, 1.0f}},
                         {{half, 0.0f, -half}, up, {1.0f, 0.0f}}, {{-half, 0.0f, -half}, up, {0.0f, 0.0f}}};
        quad.indices = {0, 1, 2, 0, 2, 3};
        scene.create("Floor").setMesh(engine->assets().createMesh(quad), engine->assets().whiteMaterial());

        const EntityId camera = scene.create("Camera").setCamera();
        scene.transform(camera).position = {0.0f, 8.0f, 0.0f};
        scene.transform(camera).rotation = Quat::lookRotation({0.0f, -1.0f, 0.0f}, {0.0f, 0.0f, -1.0f}); // looking straight down
        scene.setActiveCamera(camera);

        scene.create("Sun").setLight({.direction = {0.0f, -1.0f, 0.0f}, .color = {1.0f, 1.0f, 1.0f}, .intensity = sunIntensity});
        scene.setAmbient(ambient);
        lights(scene);

        REQUIRE(engine->beginFrame());
        return engine->renderToImage({64, 64});
    }


    const auto noLamps = [](Scene&) {};

} // namespace

TEST_CASE("a transform converts to a matrix and back, and its forward follows its rotation")
{
    const Transform original{{1.0f, -2.0f, 3.0f}, Quat::angleAxis(Angle::radians(0.7f), Vec3{1.0f, 1.0f, 0.0f}), {2.0f, 3.0f, 4.0f}};
    const Transform back = Transform::fromMatrix(original.matrix());
    CHECK(back.position.x == doctest::Approx(1.0f));
    CHECK(back.scale.z == doctest::Approx(4.0f));
    CHECK(std::abs(dot(back.rotation, original.rotation)) == doctest::Approx(1.0f));

    Transform transform;
    CHECK(transform.forward().z == doctest::Approx(-1.0f));
    transform.rotation = Quat::angleAxis(Angle::degrees(90.0f), Vec3::unitY());
    CHECK(transform.forward().x == doctest::Approx(-1.0f));
}

TEST_CASE("the matrix of a transform is the translation times the rotation times the scale, for every kind of transform")
{
    // The matrix is built directly, not by multiplying the three; it must be the same numbers as the product, for any position, rotation (also one that is not of length 1) and scale (also
    // negative or zero).
    uint32_t state = 7u;
    const auto random = [&state](float low, float high) {
        state = state * 1664525u + 1013904223u;
        return low + (high - low) * static_cast<float>((state >> 8) & 0xFFFFu) / 65535.0f;
    };
    for (int i = 0; i < 500; ++i) {
        Transform transform;
        transform.position = {random(-100, 100), random(-100, 100), random(-100, 100)};
        transform.rotation = i % 3 == 0 ? Quat{random(-1, 1), random(-1, 1), random(-1, 1), random(-1, 1)} // not normalised: the matrix is whatever the formula gives
                                         : Quat::angleAxis(Angle::radians(random(-6.3f, 6.3f)), normalize(Vec3{random(-1, 1), random(-1, 1), random(-1, 1)} + Vec3{0.01f, 0.0f, 0.0f}));
        transform.scale = {random(-5, 5), random(-5, 5), i % 7 == 0 ? 0.0f : random(-5, 5)};

        const Mat4 expected = Mat4::translation(transform.position) * Mat4::rotation(transform.rotation) * Mat4::scaling(transform.scale);
        const Mat4 actual = transform.matrix();
        for (size_t column = 0; column < 4; ++column) {
            CHECK(actual[column].x == expected[column].x);
            CHECK(actual[column].y == expected[column].y);
            CHECK(actual[column].z == expected[column].z);
            CHECK(actual[column].w == expected[column].w);
        }
    }
    CHECK(Transform{}.matrix() == Mat4::identity());
}

TEST_CASE("lights have colours and intensities, and the defaults keep the look of the old fixed light")
{
    const DirectionalLight sun;
    CHECK(sun.color.r == 1.0f);
    CHECK(sun.color.g == 1.0f);
    CHECK(sun.color.b == 1.0f);
    CHECK(sun.intensity == doctest::Approx(0.75f)); // with the default ambient 0.25, a surface facing the sun is lit fully

    const PointLight lamp;
    CHECK(lamp.intensity > 0.0f);
    CHECK(lamp.radius > 0.0f);

    auto engine = makeNullEngine();
    CHECK(engine->scene().ambient().r == doctest::Approx(0.25f));
    CHECK(engine->scene().ambient().b == doctest::Approx(0.25f));
}

TEST_CASE("point lights are components of entities")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const EntityId lamp = scene.create("Lamp").setPointLight({.color = {1.0f, 0.5f, 0.0f}, .intensity = 3.0f, .radius = 5.0f});

    CHECK(scene.hasPointLight(lamp));
    const PointLight light = scene.pointLight(lamp);
    CHECK(light.color.g == doctest::Approx(0.5f));
    CHECK(light.intensity == doctest::Approx(3.0f));
    CHECK(light.radius == doctest::Approx(5.0f));

    const EntityId plain = scene.createEntity("Plain");
    CHECK_FALSE(scene.hasPointLight(plain));
    CHECK_FALSE(scene.hasLight(lamp)); // a point light is not a directional light

    scene.setPointLight(lamp, PointLight{{0.0f, 1.0f, 0.0f}, 1.0f, 2.0f}); // replaced
    CHECK(scene.pointLight(lamp).color.g == doctest::Approx(1.0f));

    scene.destroy(lamp);
    CHECK_FALSE(scene.hasPointLight(lamp));
}

TEST_CASE("lights of an entity that does not exist are reported, not thrown")
{
    auto engine = makeNullEngine();
    const EntityId gone = engine->scene().createEntity("Gone");
    engine->scene().destroy(gone);
    engine->scene().setPointLight(gone, PointLight{});
    CHECK(std::string(lastError()).find("does not exist") != std::string::npos);
    CHECK_FALSE(engine->scene().hasPointLight(gone));
}

TEST_CASE("a surface facing the default sun is lit fully, as before lights had colours")
{
    // Normal incidence: ambient 0.25 + sun 0.75 * 1 = 1.0, so the white floor is pure white.
    const auto image = renderLitFloor(0.75f, {0.25f, 0.25f, 0.25f}, noLamps);
    if (image.empty()) return;
    const Rgb centre = pixelAt(image, 32, 32);
    CHECK(centre.r >= 253);
    CHECK(centre.g >= 253);
    CHECK(centre.b >= 253);
}

TEST_CASE("without a sun only the ambient light is left, and without that nothing")
{
    const auto ambientOnly = renderLitFloor(0.0f, {0.25f, 0.25f, 0.25f}, noLamps);
    if (ambientOnly.empty()) return;
    // 0.25 of full light in linear terms is 137 when it is stored as sRGB.
    CHECK(std::abs(pixelAt(ambientOnly, 32, 32).g - 137) <= 3);

    const auto dark = renderLitFloor(0.0f, {0.0f, 0.0f, 0.0f}, noLamps);
    CHECK(pixelAt(dark, 32, 32).r == 0);
    CHECK(pixelAt(dark, 10, 50).b == 0);

    // The light has a colour: a blue-ish ambient makes a blue-ish floor.
    const auto blue = renderLitFloor(0.0f, {0.0f, 0.0f, 0.5f}, noLamps);
    const Rgb pixel = blue.empty() ? Rgb{0, 0, 0} : pixelAt(blue, 32, 32);
    CHECK(pixel.r == 0);
    CHECK(pixel.g == 0);
    CHECK(pixel.b > 100);
}

TEST_CASE("a point light lights what is near it, in its colour, and nothing beyond its reach")
{
    // A green lamp one unit above the point below the camera. At that point the distance is 1, the fade window is
    // 1 - (1/6)^4 = 0.9992 and the attenuation 0.9992^2 / (1 + 1) = 0.4992, so the light is 0.4992 (green only): 187 as sRGB.
    const auto lit = renderLitFloor(0.0f, {0.0f, 0.0f, 0.0f}, [](Scene& scene) {
        scene.create("Lamp").setPointLight({.color = {0.0f, 1.0f, 0.0f}, .intensity = 1.0f, .radius = 6.0f});
        scene.transform(scene.find("Lamp")).position = {0.0f, 1.0f, 0.0f};
    });
    if (lit.empty()) return;
    const Rgb under = pixelAt(lit, 32, 32);
    CHECK(under.r == 0);
    CHECK(under.b == 0);
    CHECK(std::abs(under.g - 187) <= 3);

    // The farther from the lamp, the darker: the floor 3 units away is dimmer than under the lamp.
    // (The camera sees about 3.7 units to each side at the floor, so a pixel near the picture's edge is about 3.5 away.)
    const Rgb near = pixelAt(lit, 32, 32);
    const Rgb farther = pixelAt(lit, 32, 58);
    CHECK(farther.g < near.g);
    CHECK(farther.g > 0);

    // A short reach: the same lamp with a radius of 2 does not reach the edge of the picture at all.
    const auto short_ = renderLitFloor(0.0f, {0.0f, 0.0f, 0.0f}, [](Scene& scene) {
        scene.create("Lamp").setPointLight({.color = {0.0f, 1.0f, 0.0f}, .intensity = 1.0f, .radius = 2.0f});
        scene.transform(scene.find("Lamp")).position = {0.0f, 1.0f, 0.0f};
    });
    CHECK(pixelAt(short_, 32, 62).g == 0);
    CHECK(pixelAt(short_, 32, 32).g > 100);
}

TEST_CASE("several lights add up, and a light with no brightness changes nothing")
{
    const auto two = renderLitFloor(0.0f, {0.0f, 0.0f, 0.0f}, [](Scene& scene) {
        const EntityId red = scene.create("Red").setPointLight({.color = {1.0f, 0.0f, 0.0f}, .intensity = 1.0f, .radius = 6.0f});
        const EntityId blue = scene.create("Blue").setPointLight({.color = {0.0f, 0.0f, 1.0f}, .intensity = 1.0f, .radius = 6.0f});
        scene.transform(red).position = {0.0f, 1.0f, 0.0f};
        scene.transform(blue).position = {0.0f, 1.0f, 0.0f};
    });
    if (two.empty()) return;
    const Rgb centre = pixelAt(two, 32, 32);
    CHECK(centre.g == 0);
    CHECK(std::abs(centre.r - 187) <= 3);
    CHECK(std::abs(centre.b - 187) <= 3);

    const auto off = renderLitFloor(0.0f, {0.0f, 0.0f, 0.0f}, [](Scene& scene) {
        const EntityId lamp = scene.create("Off").setPointLight({.color = {1.0f, 1.0f, 1.0f}, .intensity = 0.0f, .radius = 6.0f});
        scene.transform(lamp).position = {0.0f, 1.0f, 0.0f};
    });
    CHECK(pixelAt(off, 32, 32).r == 0);
}

TEST_CASE("parts are read and written by type, and a part that is not there is null")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const EntityId lamp = scene.createEntity("Lamp");

    CHECK_FALSE(scene.has<PointLight>(lamp));
    CHECK(scene.component<PointLight>(lamp) == nullptr);

    CHECK(scene.set(lamp, PointLight{{1.0f, 0.5f, 0.25f}, 3.0f, 6.0f}));
    REQUIRE(scene.has<PointLight>(lamp));
    CHECK(scene.component<PointLight>(lamp)->radius == doctest::Approx(6.0f));

    scene.component<PointLight>(lamp)->radius = 9.0f; // the pointer is the part itself
    CHECK(scene.pointLight(lamp).radius == doctest::Approx(9.0f));

    CHECK(scene.remove<PointLight>(lamp));
    CHECK_FALSE(scene.has<PointLight>(lamp));
    CHECK_FALSE(scene.remove<PointLight>(lamp)); // it was not there any more
}

TEST_CASE("every entity has a Transform, which cannot be taken away")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const EntityId thing = scene.createEntity("Thing");

    REQUIRE(scene.has<Transform>(thing));
    CHECK(scene.component<Transform>(thing) == &scene.transform(thing));
    CHECK_FALSE(scene.remove<Transform>(thing));
    CHECK(std::string(lastError()).find("Transform") != std::string::npos);
    CHECK(scene.has<Transform>(thing));
}

TEST_CASE("the named functions and the typed ones are the same parts")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const EntityId camera = scene.createEntity("Camera");

    scene.setCamera(camera, CameraSettings{Angle::degrees(70.0f), 0.2f, 50.0f});
    REQUIRE(scene.component<CameraSettings>(camera) != nullptr);
    CHECK(scene.component<CameraSettings>(camera)->farPlane == doctest::Approx(50.0f));
    CHECK(scene.hasCamera(camera));

    scene.set(camera, CameraSettings{Angle::degrees(40.0f), 0.1f, 10.0f});
    CHECK(scene.camera(camera).farPlane == doctest::Approx(10.0f));
}

TEST_CASE("an entity that does not exist has no parts, and none can be given to it")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const EntityId gone = scene.createEntity("Gone");
    scene.destroy(gone);

    CHECK(scene.component<Transform>(gone) == nullptr);
    CHECK_FALSE(scene.has<MeshRenderer>(gone));
    CHECK_FALSE(scene.set(gone, MeshRenderer{}));
    CHECK_FALSE(scene.remove<MeshRenderer>(gone));
    CHECK(scene.component<PointLight>(NullEntityId) == nullptr);
}

TEST_CASE("taking the camera part away from the active camera leaves the scene without an active camera")
{
    auto engine = makeNullEngine();
    Scene& scene = engine->scene();
    const EntityId camera = scene.createEntity("Camera");
    scene.setCamera(camera, CameraSettings{});
    scene.setActiveCamera(camera);
    REQUIRE(scene.activeCamera() == camera);

    CHECK(scene.remove<CameraSettings>(camera));
    CHECK(scene.activeCamera() == NullEntityId);
}

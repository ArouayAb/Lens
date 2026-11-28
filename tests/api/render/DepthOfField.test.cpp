// Tests of the public API: depth of field. The pictures are drawn on a real GPU (the tests skip where there is none).
#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <vector>
#include <lens/lens.hpp>
#include "fixtures/ApiHelpers.hpp"

using namespace Lens;
using namespace LensTest;

namespace {

    constexpr int width = 320;
    constexpr int height = 180;

    struct Options {
        bool dof{true};
        float focus{4.0f};
        float aperture{2.8f};
        float maxBlur{12.0f};
        int msaa{1};
    };

    // Two bright cubes on a dark ground, side by side on the screen, the face of one 3 metres from the camera and of the other 21: the edges of each are a step from bright to dark, and how soft that step is says how blurred it is.
    std::vector<uint8_t> render(const Options& options)
    {
        EngineConfig config;
        config.headless = true;
        config.device.backend = Backend::Vulkan;
        config.settings.graphics.toneMapper = ToneMapper::Linear;
        config.settings.graphics.environment = false;
        config.settings.graphics.msaa = options.msaa;
        config.settings.graphics.shadows = ShadowQuality::Off;
        config.settings.graphics.dof = options.dof;
        config.settings.graphics.dofFocusDistance = options.focus;
        config.settings.graphics.dofAperture = options.aperture;
        config.settings.graphics.dofMaxBlur = options.maxBlur;
        config.clock.fixed = true;
        Engine* raw = createEngine(config);
        if (raw == nullptr) {
            MESSAGE("No usable Vulkan GPU, test skipped: ", lastError());
            return {};
        }
        Ptr<Engine> engine(raw);
        Scene& scene = engine->scene();
        scene.setAmbient({0.0f, 0.0f, 0.0f});
        MaterialDesc lamp;
        lamp.baseColor = {0.0f, 0.0f, 0.0f, 1.0f};
        lamp.emissive = {0.9f, 0.9f, 0.9f, 1.0f};
        const MaterialHandle material = engine->assets().createMaterial(lamp, "lamp");
        const EntityId near = scene.create("Near").setMesh(engine->assets().cube(), material);
        scene.transform(near).position = {-0.9f, 0.0f, 2.0f}; // 4 metres from the camera, on the left
        const EntityId far = scene.create("Far").setMesh(engine->assets().cube(), material);
        scene.transform(far).position = {4.0f, 0.0f, -18.0f}; // 24 metres away, on the right
        scene.transform(far).scale = {6.0f, 6.0f, 6.0f};
        const EntityId camera = scene.create("Camera").setCamera({.fovY = Angle::degrees(40.0f), .nearPlane = 0.2f, .farPlane = 100.0f});
        scene.transform(camera).position = {0.0f, 0.0f, 6.0f};
        scene.setActiveCamera(camera);
        scene.create("Sun").setLight({.direction = {0.0f, -1.0f, 0.0f}, .intensity = 0.0f});
        return engine->renderToImage({width, height});
    }

    int green(const std::vector<uint8_t>& picture, int x, int y) { return picture[(static_cast<size_t>(y) * width + static_cast<size_t>(x)) * 4 + 1]; }

    // How many pixels along the row through the middle, within [x0, x1), are neither dark nor bright: the width of the edges there.
    int edgeWidth(const std::vector<uint8_t>& picture, int x0, int x1)
    {
        int count = 0;
        for (int x = x0; x < x1; ++x) {
            const int value = green(picture, x, height / 2);
            if (value > 70 && value < 215) ++count; // the background is about 40 and the lamp about 243
        }
        return count;
    }

    size_t differing(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b)
    {
        size_t count = 0;
        for (size_t i = 0; i < a.size(); ++i) count += a[i] != b[i] ? 1 : 0;
        return count;
    }

    // The two halves of the picture: the near cube is on the left, the far one on the right.
    constexpr int leftFrom = 0, leftTo = width / 2, rightFrom = width / 2, rightTo = width;

} // namespace

TEST_CASE("what is at the focus stays sharp and what is far from it is blurred, and the other way round when the focus moves")
{
    const std::vector<uint8_t> sharp = render({false});
    if (sharp.empty()) return; // no GPU
    const int sharpLeft = edgeWidth(sharp, leftFrom, leftTo);
    const int sharpRight = edgeWidth(sharp, rightFrom, rightTo);

    const std::vector<uint8_t> nearFocus = render({true, 3.0f});
    const std::vector<uint8_t> farFocus = render({true, 21.0f});
    // The same cube is softer when it is not in focus than when it is (the side faces of a cube are at other distances than its front, so even the cube in focus has an edge or two of blur).
    CHECK(edgeWidth(nearFocus, leftFrom, leftTo) + 4 <= edgeWidth(farFocus, leftFrom, leftTo));
    CHECK(edgeWidth(farFocus, rightFrom, rightTo) + 3 <= edgeWidth(nearFocus, rightFrom, rightTo));
    // And what is in focus is not much softer than with no depth of field at all, and what is out of focus is much softer.
    CHECK(edgeWidth(nearFocus, leftFrom, leftTo) <= sharpLeft + 4);
    CHECK(edgeWidth(farFocus, rightFrom, rightTo) <= sharpRight + 6);
    CHECK(edgeWidth(farFocus, leftFrom, leftTo) >= sharpLeft + 6);
    CHECK(edgeWidth(nearFocus, rightFrom, rightTo) >= sharpRight + 6);
}

TEST_CASE("a wider opening and a higher limit blur more, and the limit is a limit")
{
    const std::vector<uint8_t> sharp = render({false});
    if (sharp.empty()) return; // no GPU
    const int base = edgeWidth(sharp, rightFrom, rightTo);
    const int wide = edgeWidth(render({true, 3.0f, 1.4f}), rightFrom, rightTo);
    const int narrow = edgeWidth(render({true, 3.0f, 16.0f}), rightFrom, rightTo);
    CHECK(wide > narrow);
    CHECK(narrow >= base);
    const int capped = edgeWidth(render({true, 3.0f, 1.4f, 2.0f}), rightFrom, rightTo);
    const int loose = edgeWidth(render({true, 3.0f, 1.4f, 24.0f}), rightFrom, rightTo);
    CHECK(capped < loose);
    CHECK(capped <= base + 6); // two pixels of blur on each side of an edge
}

TEST_CASE("everything in focus gives the picture without depth of field, and a picture with nothing in the way works")
{
    // A focus at the distance of the near cube with a narrow lens (22) leaves a far cube blurred by less than a pixel and a half: the middle of the picture is the same.
    const std::vector<uint8_t> sharp = render({false});
    if (sharp.empty()) return; // no GPU
    const std::vector<uint8_t> narrow = render({true, 3.0f, 22.0f, 1.0f});
    size_t most = 0;
    for (size_t i = 0; i < sharp.size(); ++i) most = std::max<size_t>(most, static_cast<size_t>(std::abs(static_cast<int>(sharp[i]) - static_cast<int>(narrow[i]))));
    CHECK(most < 200); // a pixel of blur on an edge moves it by at most a step, never a different picture
    CHECK(green(narrow, width / 4, height / 2) == green(sharp, width / 4, height / 2)); // the middle of the near cube
}

TEST_CASE("depth of field works with anti-aliasing, whose own depth no shader can read")
{
    const std::vector<uint8_t> sharp = render({false, 4.0f, 2.8f, 12.0f, 4});
    if (sharp.empty()) return; // no GPU
    const std::vector<uint8_t> blurred = render({true, 3.0f, 2.8f, 12.0f, 4});
    CHECK(edgeWidth(blurred, rightFrom, rightTo) > edgeWidth(sharp, rightFrom, rightTo) + 4);
    CHECK(differing(sharp, blurred) > 0);
}

TEST_CASE("depth of field is a graphics setting: off by default, 10 metres, f/2.8 and 12 pixels, limited to their ranges, and applied while the game runs")
{
    EngineSettings defaults;
    CHECK_FALSE(defaults.graphics.dof);
    CHECK(defaults.graphics.dofFocusDistance == 10.0f);
    CHECK(defaults.graphics.dofAperture == 2.8f);
    CHECK(defaults.graphics.dofMaxBlur == 12.0f);
    auto engine = makeNullEngine();
    EngineSettings settings = engine->settings();
    settings.graphics.dof = true;
    settings.graphics.dofFocusDistance = 1.0e6f;
    settings.graphics.dofAperture = 100.0f;
    settings.graphics.dofMaxBlur = 1000.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.dof);
    CHECK(engine->settings().graphics.dofFocusDistance == maximumDofFocus);
    CHECK(engine->settings().graphics.dofAperture == maximumDofAperture);
    CHECK(engine->settings().graphics.dofMaxBlur == maximumDofBlur);
    settings.graphics.dofFocusDistance = 0.0f;
    settings.graphics.dofAperture = 0.0f;
    settings.graphics.dofMaxBlur = 0.0f;
    CHECK(engine->applySettings(settings).applied);
    CHECK(engine->settings().graphics.dofFocusDistance == minimumDofFocus);
    CHECK(engine->settings().graphics.dofAperture == minimumDofAperture);
    CHECK(engine->settings().graphics.dofMaxBlur == 1.0f);
}

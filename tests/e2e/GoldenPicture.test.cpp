// End-to-end: the demo scene drawn on a real GPU looks like the golden picture (skipped where there is no GPU).
//
// When the look changes on purpose, run the tests once with LENS_UPDATE_GOLDEN=1: the golden picture is then rewritten from what is drawn, and
// the change shows up in the diff of the commit, where a reviewer can look at it.
#include <doctest/doctest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>
#include "platform/files/ImageIO.hpp"
#include "compare/ImageDiff.hpp"
#include "Programs.hpp"

using namespace LensTest;
namespace fs = std::filesystem;

namespace {

    constexpr const char* sunLine = R"("light": { "direction": [-0.5, -1.0, -0.3] })";
    constexpr const char* movedSunLine = R"("light": { "direction": [0.6, -1.0, 0.4] })";

    struct GoldenScene {
        const char* tag;     // the name of the golden picture: tests/e2e/golden/<tag>.png
        const char* time;    // the moment of the scripts (the cubes spin and circle)
    };
    const GoldenScene goldenScenes[] = {{"demo_320x180", "1.0"}, {"demo_t2_320x180", "2.5"}};

    // Draws the demo scene (or the scene file given) and returns the picture; empty when there is no GPU (and says so).
    Lens::ImageData draw(const std::string& name, const std::string& time, const std::string& sceneFile = {})
    {
        const fs::path picture = Programs::scratchFile(name + ".png");
        std::vector<std::string> arguments = {"--output", picture.string(), "--width", "320", "--height", "180", "--time", time};
        if (!sceneFile.empty()) arguments.insert(arguments.end(), {"--scene", sceneFile});
        const ProcessResult drawn = runProcess(Programs::offscreen, arguments);
        REQUIRE(drawn.started);
        if (drawn.exitCode != 0) {
            if (Programs::looksLikeNoGpu(drawn.output)) {
                MESSAGE("No usable GPU, test skipped: ", drawn.output);
                return {};
            }
            FAIL("lens_offscreen failed: " << drawn.output);
        }
        REQUIRE(fs::exists(picture));
        return Lens::loadImage(picture);
    }

    bool updating()
    {
        const char* update = std::getenv("LENS_UPDATE_GOLDEN");
        return update != nullptr && std::string(update) == "1";
    }

} // namespace

TEST_CASE("each golden scene looks like its golden picture, and a failure leaves a heatmap of where it differs")
{
    for (const GoldenScene& scene : goldenScenes) {
        CAPTURE(scene.tag);
        const fs::path golden = fs::path(LENS_GOLDEN_DIR) / (std::string(scene.tag) + ".png");
        const Lens::ImageData actual = draw(scene.tag, scene.time);
        if (actual.pixels.empty()) return; // no GPU
        if (updating()) {
            Lens::saveImage(golden, actual);
            MESSAGE("The golden picture was rewritten: ", golden.string());
            continue;
        }
        const Lens::ImageData expected = Lens::loadImage(golden);
        const ImageDifference difference = compareImages(actual, expected);
        const bool close = isCloseEnough(difference);
        if (!close) {
            const fs::path heatmap = Programs::scratchFile(std::string(scene.tag) + "_heatmap.png");
            Lens::saveImage(heatmap, differenceHeatmap(actual, expected));
            MESSAGE("Look at where it differs: ", heatmap.string());
        }
        INFO("mean difference " << difference.mean << " per channel, " << difference.outlierShare * 100.0 << "% of pixels differ a lot");
        CHECK(difference.sameSize);
        CHECK(close);
    }
}

TEST_CASE("a light that moved fails the golden compare, and the heatmap shows the picture it changed")
{
    const fs::path original = fs::path(LENS_RESOURCE_DIR) / "scenes/demo.json";
    std::ifstream in(original);
    std::stringstream text;
    text << in.rdbuf();
    std::string scene = text.str();
    const size_t at = scene.find(sunLine);
    REQUIRE(at != std::string::npos); // the demo still has the sun this test moves
    scene.replace(at, std::string(sunLine).size(), movedSunLine);
    const fs::path moved = Programs::scratchFile("demo_moved_sun.json");
    std::ofstream(moved) << scene;

    const Lens::ImageData actual = draw("demo_moved_sun", "1.0", moved.string());
    if (actual.pixels.empty()) return;
    const Lens::ImageData expected = Lens::loadImage(fs::path(LENS_GOLDEN_DIR) / "demo_320x180.png");
    const ImageDifference difference = compareImages(actual, expected);
    CHECK_FALSE(isCloseEnough(difference));
    const Lens::ImageData heat = differenceHeatmap(actual, expected);
    REQUIRE(heat.pixels.size() == expected.pixels.size());
    size_t red = 0;
    for (size_t i = 0; i < heat.pixels.size(); i += 4) red += heat.pixels[i] >= 64 && heat.pixels[i + 1] == 0 ? 1 : 0;
    CHECK(red > heat.pixels.size() / 4 / 50); // more than 2% of the picture is marked
}

TEST_CASE("Collector's picture has its HUD on top: the coins in gold at the top left, and the time at the top right")
{
    const fs::path picture = Programs::scratchFile("collector_hud.png");
    const ProcessResult drawn = runProcess(Programs::collector, {"--headless", "--frames", "5", "--screenshot", picture.string()});
    REQUIRE(drawn.started);
    if (drawn.exitCode != 0) {
        if (Programs::looksLikeNoGpu(drawn.output)) {
            MESSAGE("No usable GPU, test skipped: ", drawn.output);
            return;
        }
        FAIL("lens_collector failed: " << drawn.output);
    }
    REQUIRE(fs::exists(picture));

    const Lens::ImageData image = Lens::loadImage(picture);
    REQUIRE(image.width > 400);
    const auto at = [&](uint32_t x, uint32_t y) { return &image.pixels[(static_cast<size_t>(y) * image.width + x) * 4]; };
    // The text is gold (255, 200, 60) on a dimmed bar; count the gold pixels in the left third of the bar and bright ones in its right third.
    int gold = 0;
    int bright = 0;
    for (uint32_t y = 0; y < 48; ++y) {
        for (uint32_t x = 0; x < image.width / 3; ++x) {
            const uint8_t* pixel = at(x, y);
            if (pixel[0] > 220 && pixel[1] > 150 && pixel[1] < 230 && pixel[2] < 120) ++gold;
        }
        for (uint32_t x = image.width * 2 / 3; x < image.width; ++x) {
            const uint8_t* pixel = at(x, y);
            if (pixel[0] > 200 && pixel[1] > 200 && pixel[2] > 200) ++bright;
        }
    }
    CHECK(gold > 40);
    CHECK(bright > 40);
}

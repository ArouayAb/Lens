// End-to-end: the demo scene drawn on a real GPU looks like the golden picture (skipped where there is no GPU).
//
// When the look changes on purpose, run the tests once with LENS_UPDATE_GOLDEN=1: the golden picture is then rewritten from what is drawn, and
// the change shows up in the diff of the commit, where a reviewer can look at it.
#include <doctest/doctest.h>

#include <cstdlib>
#include <filesystem>
#include "platform/files/ImageIO.hpp"
#include "compare/ImageDiff.hpp"
#include "Programs.hpp"

using namespace LensTest;
namespace fs = std::filesystem;

TEST_CASE("the demo scene looks like the golden picture")
{
    const fs::path golden = fs::path(LENS_GOLDEN_DIR) / "demo_320x180.png";
    const fs::path picture = Programs::scratchFile("demo.png");

    const ProcessResult drawn = runProcess(Programs::offscreen, {"--output", picture.string(), "--width", "320", "--height", "180", "--time", "1.0"});
    REQUIRE(drawn.started);
    if (drawn.exitCode != 0) {
        if (Programs::looksLikeNoGpu(drawn.output)) {
            MESSAGE("No usable GPU, test skipped: ", drawn.output);
            return;
        }
        FAIL("lens_offscreen failed: " << drawn.output);
    }
    REQUIRE(fs::exists(picture));

    if (const char* update = std::getenv("LENS_UPDATE_GOLDEN"); update != nullptr && std::string(update) == "1") {
        fs::copy_file(picture, golden, fs::copy_options::overwrite_existing);
        MESSAGE("The golden picture was rewritten: ", golden.string());
        return;
    }

    const Lens::ImageData actual = Lens::loadImage(picture);
    const Lens::ImageData expected = Lens::loadImage(golden);
    const ImageDifference difference = compareImages(actual, expected);
    INFO("mean difference " << difference.mean << " per channel, " << difference.outlierShare * 100.0 << "% of pixels differ a lot; the new picture is " << picture.string());
    CHECK(difference.sameSize);
    CHECK(isCloseEnough(difference));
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

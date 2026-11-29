// The helpers of the end-to-end tests are tested too: a test that cannot be trusted is worse than none.
#include <doctest/doctest.h>

#include <filesystem>
#include "compare/ImageDiff.hpp"
#include "Programs.hpp"

using namespace LensTest;

namespace {

    Lens::ImageData solid(uint32_t width, uint32_t height, uint8_t value)
    {
        Lens::ImageData image;
        image.width = width;
        image.height = height;
        image.pixels.assign(static_cast<size_t>(width) * height * 4, value);
        return image;
    }

} // namespace

TEST_CASE("a program's output, both streams, and its exit code come back")
{
    const ProcessResult ok = runProcess(Programs::inspect, {LENS_RESOURCE_DIR "/scenes/demo.json"});
    CHECK(ok.started);
    CHECK(ok.exitCode == 0);
    CHECK_FALSE(ok.signaled);
    CHECK_FALSE(ok.output.empty());

    const ProcessResult failed = runProcess(Programs::inspect, {"/definitely/not/here.json"});
    CHECK(failed.started);
    CHECK(failed.exitCode != 0);
    CHECK_FALSE(failed.output.empty()); // the message goes to the standard error, and is caught too
}

TEST_CASE("a program that is not there is reported as not started, not as a crash")
{
    const ProcessResult result = runProcess("/definitely/not/a/program");
    CHECK_FALSE(result.started);
    CHECK_FALSE(result.signaled);
    CHECK(result.output.empty());
}

TEST_CASE("variables given to a program reach it")
{
    // Collector reads no variable that changes its output, but LENS_BACKEND=null changes which backend the demo-style examples draw with.
    const ProcessResult withEnvironment = runProcess(Programs::offscreen, {"--output", Programs::scratchFile("environment.png").string(), "--width", "8", "--height", "8"},
                                                     {{"LENS_BACKEND", "null"}});
    REQUIRE(withEnvironment.started);
    CHECK(withEnvironment.exitCode == 0);
    CHECK(matches(withEnvironment.output, "Null device"));
}

TEST_CASE("matches finds a pattern anywhere, and can ignore the case")
{
    CHECK(matches("a Vulkan error", "Vulkan"));
    CHECK_FALSE(matches("a Vulkan error", "vulkan"));
    CHECK(matches("a Vulkan error", "vulkan", /*ignoreCase=*/true));
    CHECK_FALSE(matches("", "x"));
}

TEST_CASE("identical pictures have no difference, and different sizes are reported as such")
{
    const ImageDifference same = compareImages(solid(4, 4, 100), solid(4, 4, 100));
    CHECK(same.sameSize);
    CHECK(same.mean == 0.0);
    CHECK(same.outlierShare == 0.0);
    CHECK(isCloseEnough(same));

    const ImageDifference sizes = compareImages(solid(4, 4, 100), solid(4, 5, 100));
    CHECK_FALSE(sizes.sameSize);
    CHECK_FALSE(isCloseEnough(sizes));
}

TEST_CASE("the mean and the outliers are measured per pixel and channel, and alpha is ignored")
{
    Lens::ImageData a = solid(2, 2, 100);
    Lens::ImageData b = solid(2, 2, 100);
    b.pixels[0] = 110; // one channel of one pixel, 10 apart: below the outlier level
    const ImageDifference small = compareImages(a, b);
    CHECK(small.mean == doctest::Approx(10.0 / 12.0));
    CHECK(small.outlierShare == 0.0);

    b.pixels[4] = 200; // 100 apart: an outlier
    const ImageDifference large = compareImages(a, b);
    CHECK(large.outlierShare == doctest::Approx(0.25));

    Lens::ImageData c = solid(2, 2, 100);
    c.pixels[3] = 0; // alpha only
    CHECK(compareImages(a, c).mean == 0.0);
}

TEST_CASE("the tolerance decides: a small mean passes, a large mean or many outliers do not")
{
    ImageDifference difference;
    difference.mean = 1.0;
    difference.outlierShare = 0.01;
    CHECK(isCloseEnough(difference));
    difference.mean = 3.0;
    CHECK_FALSE(isCloseEnough(difference));
    difference.mean = 1.0;
    difference.outlierShare = 0.5;
    CHECK_FALSE(isCloseEnough(difference));
    CHECK(isCloseEnough(difference, {2.0, 0.6}));
}

TEST_CASE("the difference heatmap is red where the pictures are far apart, a dark copy where they are close, and empty for different sizes")
{
    Lens::ImageData a = solid(4, 4, 100);
    Lens::ImageData b = solid(4, 4, 100);
    b.pixels[(1 * 4 + 2) * 4] = 250; // one pixel far apart
    const Lens::ImageData heat = differenceHeatmap(a, b);
    REQUIRE(heat.pixels.size() == a.pixels.size());
    const size_t hot = (1 * 4 + 2) * 4;
    CHECK(heat.pixels[hot] == 255);
    CHECK(heat.pixels[hot + 1] == 0);
    CHECK(heat.pixels[0] == 100 / 4); // close: the dark picture
    CHECK(heat.pixels[3] == 255);
    CHECK(differenceHeatmap(solid(4, 4, 1), solid(4, 5, 1)).pixels.empty());
}

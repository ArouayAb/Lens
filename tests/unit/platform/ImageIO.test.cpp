// Tests of ImageIO.
#include <doctest/doctest.h>

#include "engine/DebugDrawImpl.hpp"
#include <lens/Engine.hpp>
#include "platform/ImageIO.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("images survive a round trip through a PNG file")
{
    const ImageData image = makeCheckerboard(32, 4);
    const auto path = std::filesystem::temp_directory_path() / "lens_image_roundtrip.png";

    saveImage(path, image);
    const ImageData loaded = loadImage(path);
    std::filesystem::remove(path);

    CHECK(loaded.width == 32);
    CHECK(loaded.height == 32);
    CHECK(loaded.pixels == image.pixels);
}

TEST_CASE("loading a missing image reports which file it was")
{
    CHECK_THROWS_WITH_AS(static_cast<void>(loadImage("/definitely/not/here.png")), doctest::Contains("here.png"), std::runtime_error);
}

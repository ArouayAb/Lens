// Tests of ImageIO: ImageIO.
#include <doctest/doctest.h>

#include <lens/core/Shapes.hpp>
#include <fstream>
#include <string>
#include <vector>
#include "data/TestResources.hpp"
#include "platform/files/ImageIO.hpp"

using namespace Lens;
using namespace LensTest;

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

TEST_CASE("an image file in any common format is loaded as four bytes per pixel")
{
    const ImageData loaded = loadImage(checkerImage);
    CHECK(loaded.width > 0);
    CHECK(loaded.height > 0);
    CHECK(loaded.pixels.size() == static_cast<size_t>(loaded.width) * loaded.height * 4);
}

TEST_CASE("an image can be decoded from bytes in memory, and garbage is refused")
{
    const ImageData image = makeCheckerboard(16, 2);
    const auto path = std::filesystem::temp_directory_path() / "lens_image_memory.png";
    savePng(path, image);
    std::ifstream file(path, std::ios::binary);
    const std::vector<char> raw((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    file.close();
    std::filesystem::remove(path);

    const std::vector<uint8_t> bytes(raw.begin(), raw.end());
    const ImageData decoded = loadImageFromMemory(bytes);
    CHECK(decoded.width == 16);
    CHECK(decoded.pixels == image.pixels);

    const std::vector<uint8_t> garbage{1, 2, 3, 4, 5, 6, 7, 8};
    CHECK_THROWS_WITH_AS(static_cast<void>(loadImageFromMemory(garbage)), doctest::Contains("decode"), std::runtime_error);
}

TEST_CASE("a picture can be written as a raw ppm, without its alpha channel, and writing to a bad place is reported")
{
    ImageData image{2, 1, {10, 20, 30, 255, 40, 50, 60, 128}};
    const auto path = std::filesystem::temp_directory_path() / "lens_image_raw.ppm";
    saveImage(path, image);

    std::ifstream file(path, std::ios::binary);
    std::string header;
    std::getline(file, header);
    CHECK(header == "P6");
    std::getline(file, header);
    CHECK(header == "2 1");
    std::getline(file, header);
    CHECK(header == "255");
    std::vector<char> pixels(6);
    file.read(pixels.data(), 6);
    CHECK(static_cast<uint8_t>(pixels[0]) == 10);
    CHECK(static_cast<uint8_t>(pixels[3]) == 40);
    CHECK(static_cast<uint8_t>(pixels[5]) == 60); // the alpha bytes (255, 128) are not in the file
    file.close();
    std::filesystem::remove(path);

    CHECK_THROWS_WITH_AS(saveImage("/definitely/not/here/picture.png", image), doctest::Contains("picture.png"), std::runtime_error);
    CHECK_THROWS_WITH_AS(saveImage("/definitely/not/here/picture.ppm", image), doctest::Contains("picture.ppm"), std::runtime_error);
}

TEST_CASE("a picture encoded to PNG in memory decodes to the same pixels, at any size")
{
    for (const uint32_t width : {1u, 3u, 17u}) {
        ImageData image;
        image.width = width;
        image.height = 2;
        for (uint32_t i = 0; i < width * 2; ++i) image.pixels.insert(image.pixels.end(), {static_cast<uint8_t>(i * 7), static_cast<uint8_t>(255 - i), static_cast<uint8_t>(i), static_cast<uint8_t>(i % 2 ? 255 : 128)});
        const std::vector<uint8_t> png = encodePng(image);
        REQUIRE(png.size() > 8);
        CHECK(std::string(png.begin() + 1, png.begin() + 4) == "PNG");
        const ImageData back = loadImageFromMemory(png);
        CHECK(back.width == width);
        CHECK(back.height == 2);
        CHECK(back.pixels == image.pixels);
    }
}

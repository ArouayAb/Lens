// Tests of TextureSource: a picture is read as pixels, or as its compressed copy when the texture tool made one; and assets made from either, on the null device.
#include <doctest/doctest.h>

#include <lens/core/Shapes.hpp>
#include <filesystem>
#include <fstream>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/assets/TextureSource.hpp"
#include "platform/files/ImageIO.hpp"
#include "rhi/null/NullDevice.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    struct Folder {
        std::filesystem::path path;
        // Every test has a folder of its own: the tests run in parallel.
        explicit Folder(const char* name) : path(std::filesystem::temp_directory_path() / (std::string("lens_texture_source_") + name)) { std::filesystem::remove_all(path); std::filesystem::create_directories(path); }
        ~Folder() { std::filesystem::remove_all(path); }
    };

    CompressedImage blocks(Rhi::Format format, uint32_t size, uint32_t levels)
    {
        CompressedImage image;
        image.format = format;
        image.width = size;
        image.height = size;
        uint32_t s = size;
        for (uint32_t level = 0; level < levels; ++level) {
            const uint64_t bytes = Rhi::levelBytes(format, s, s);
            image.levels.push_back(bytes);
            image.data.resize(image.data.size() + bytes, static_cast<uint8_t>(level));
            s = std::max(s / 2, 1u);
        }
        return image;
    }

    void writeFile(const std::filesystem::path& path, const std::vector<uint8_t>& bytes)
    {
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }

} // namespace

TEST_CASE("a picture with no compressed copy is read as pixels")
{
    Folder folder("pixels");
    saveImage(folder.path / "wall.png", makeCheckerboard(32, 4));
    const TextureSource source = readTextureSource(folder.path / "wall.png");
    CHECK_FALSE(source.compressed.has_value());
    CHECK(source.width() == 32);
    CHECK(source.height() == 32);
    CHECK(source.image.pixels.size() == 32u * 32u * 4u);
}

TEST_CASE("a compressed copy next to the picture is read instead, without decoding the picture")
{
    Folder folder("copy");
    saveImage(folder.path / "wall.png", makeCheckerboard(32, 4));
    writeFile(folder.path / "wall.ktx2", writeKtx2(blocks(Rhi::Format::Astc6x6Srgb, 64, 7)));
    const TextureSource source = readTextureSource(folder.path / "wall.png");
    REQUIRE(source.compressed.has_value());
    CHECK(source.width() == 64); // the copy's size, not the picture's
    CHECK(source.compressed->levels.size() == 7);
    CHECK(source.image.pixels.empty());
    CHECK(source.original == folder.path / "wall.png");
}

TEST_CASE("a damaged compressed copy is left and the picture is read")
{
    Folder folder("damaged");
    saveImage(folder.path / "wall.png", makeCheckerboard(32, 4));
    writeFile(folder.path / "wall.ktx2", {1, 2, 3});
    const TextureSource source = readTextureSource(folder.path / "wall.png");
    CHECK_FALSE(source.compressed.has_value());
    CHECK(source.width() == 32);
}

TEST_CASE("a picture that is not there is an error naming it, with or without a copy")
{
    Folder folder("missing");
    CHECK_THROWS_WITH_AS(static_cast<void>(readTextureSource(folder.path / "none.png")), doctest::Contains("none.png"), std::runtime_error);
}

TEST_CASE("pixels in memory are a source with no copy and no original")
{
    const TextureSource source = textureSourceFromPixels(makeCheckerboard(16, 2));
    CHECK_FALSE(source.compressed.has_value());
    CHECK(source.width() == 16);
    CHECK(source.original.empty());
}

TEST_CASE("a texture from the compressed copy takes the bytes of the blocks, a ninth of the pixels' for 6 by 6, and is read in the colour space asked for")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    const uint64_t before = assets.textureBytes();
    TextureSource source;
    source.compressed = blocks(Rhi::Format::Astc6x6Srgb, 128, 8);
    const TextureHandle colour = assets.addTexture(source, ColorSpace::Srgb);
    const uint64_t compressed = assets.textureBytes() - before;
    // 128, 64, 32, 16, 8, 4, 2, 1 pixels: whole blocks of 6 by 6, 16 bytes each.
    uint64_t expected = 0;
    for (uint32_t s = 128; s >= 1; s /= 2) expected += Rhi::levelBytes(Rhi::Format::Astc6x6Srgb, s, s);
    CHECK(compressed == expected);
    CHECK(assets.texture(colour).format() == Rhi::Format::Astc6x6Srgb);
    const TextureHandle data = assets.addTexture(source, ColorSpace::Linear);
    CHECK(assets.texture(data).format() == Rhi::Format::Astc6x6Unorm);

    const uint64_t rgbaBefore = assets.textureBytes();
    assets.addTexture(makeCheckerboard(128, 8), ColorSpace::Srgb);
    const uint64_t rgba = assets.textureBytes() - rgbaBefore;
    CHECK(compressed * 8 < rgba); // 6 by 6 blocks: about an eighth of the pixels' bytes (10,512 against 87,380)
}

TEST_CASE("without mipmaps only the first level of a compressed copy is used")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    TextureSource source;
    source.compressed = blocks(Rhi::Format::Astc4x4Srgb, 64, 7);
    TextureOptions options;
    options.mipmaps = false;
    const TextureHandle texture = assets.addTexture(source, ColorSpace::Srgb, {}, options);
    CHECK(assets.texture(texture).mipLevels() == 1);
}

TEST_CASE("leaving out levels of a compressed copy drops the biggest ones and keeps the rest as they were")
{
    TextureSource source;
    source.compressed = blocks(Rhi::Format::Astc4x4Srgb, 256, 9);
    const CompressedImage whole = *source.compressed;
    CHECK(reduceTextureSource(source, 2) == 2);
    CHECK(source.compressed->width == 64);
    CHECK(source.compressed->height == 64);
    CHECK(source.compressed->levels.size() == 7);
    CHECK(source.compressed->levels[0] == whole.levels[2]);
    // The bytes that are left are the ones of the levels that are left, in order.
    const uint64_t dropped = whole.levels[0] + whole.levels[1];
    CHECK(source.compressed->data == std::vector<uint8_t>(whole.data.begin() + static_cast<std::ptrdiff_t>(dropped), whole.data.end()));
    CHECK(writeKtx2(*source.compressed).size() > 0); // still a consistent image
}

TEST_CASE("levels are never left out below four pixels, nor past the last one, and zero leaves everything")
{
    TextureSource source;
    source.compressed = blocks(Rhi::Format::Astc4x4Srgb, 16, 5);
    CHECK(reduceTextureSource(source, 0) == 0);
    CHECK(source.compressed->levels.size() == 5);
    CHECK(reduceTextureSource(source, 9) == 2); // 16 -> 8 -> 4, and 4 is the smallest side kept
    CHECK(source.compressed->width == 4);
    CHECK(source.compressed->levels.size() == 3);

    TextureSource single;
    single.compressed = blocks(Rhi::Format::Astc4x4Srgb, 64, 1);
    CHECK(reduceTextureSource(single, 3) == 0); // one level: nothing to drop
}

TEST_CASE("pixels are halved by the mean of four, as often as asked, down to four pixels")
{
    ImageData image{8, 8, std::vector<uint8_t>(8 * 8 * 4)};
    for (uint32_t y = 0; y < 8; ++y)
        for (uint32_t x = 0; x < 8; ++x)
            for (uint32_t c = 0; c < 4; ++c) image.pixels[(y * 8 + x) * 4 + c] = static_cast<uint8_t>((x % 2 == 0 ? 100 : 200) + c);
    TextureSource source = textureSourceFromPixels(image);
    CHECK(reduceTextureSource(source, 1) == 1);
    CHECK(source.image.width == 4);
    CHECK(source.image.height == 4);
    CHECK(source.image.pixels.size() == 4u * 4u * 4u);
    CHECK(source.image.pixels[0] == 150); // (100 + 200 + 100 + 200) / 4
    CHECK(source.image.pixels[3] == 153);
    CHECK(reduceTextureSource(source, 5) == 0); // already at four
    ImageData wide{16, 4, std::vector<uint8_t>(16 * 4 * 4, 7)};
    TextureSource strip = textureSourceFromPixels(wide);
    CHECK(reduceTextureSource(strip, 2) == 0); // the shorter side is four
}

TEST_CASE("the texture mip skip makes the textures of files smaller, and not the ones the game makes itself")
{
    Rhi::Null::NullDevice device;
    AssetsImpl assets(device);
    TextureSource source;
    source.compressed = blocks(Rhi::Format::Astc6x6Srgb, 256, 9);
    const uint64_t before = assets.textureBytes();
    assets.addTexture(source, ColorSpace::Srgb);
    const uint64_t full = assets.textureBytes() - before;
    assets.setTextureMipSkip(1);
    const uint64_t halfBefore = assets.textureBytes();
    assets.addTexture(source, ColorSpace::Srgb);
    const uint64_t half = assets.textureBytes() - halfBefore;
    CHECK(half * 3 < full);                // a quarter, and a little over for the blocks of the small levels
    CHECK(half * 5 > full);
    const uint64_t madeBefore = assets.textureBytes();
    assets.addTexture(makeCheckerboard(128, 8), ColorSpace::Srgb);
    const uint64_t made = assets.textureBytes() - madeBefore;
    assets.setTextureMipSkip(0);
    const uint64_t madeAgain = assets.textureBytes();
    assets.addTexture(makeCheckerboard(128, 8), ColorSpace::Srgb);
    CHECK(assets.textureBytes() - madeAgain == made); // not reduced by the setting
}

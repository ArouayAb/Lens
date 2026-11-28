// Tests of the KTX2 reader and writer: what is written is read back, the layout follows the specification, and damaged files are refused with a reason.
#include <doctest/doctest.h>

#include <cstring>
#include <filesystem>
#include <fstream>
#include "platform/files/Ktx2.hpp"

using namespace Lens;

namespace {

    // An image whose bytes say where they are: every level has its own pattern, so a swapped or shifted level shows.
    CompressedImage sample(Rhi::Format format, uint32_t width, uint32_t height, uint32_t levels)
    {
        CompressedImage image;
        image.format = format;
        image.width = width;
        image.height = height;
        uint32_t w = width, h = height;
        for (uint32_t level = 0; level < levels; ++level) {
            const uint64_t size = Rhi::levelBytes(format, w, h);
            image.levels.push_back(size);
            for (uint64_t i = 0; i < size; ++i) image.data.push_back(static_cast<uint8_t>(level * 37 + i * 7));
            w = std::max(w / 2, 1u);
            h = std::max(h / 2, 1u);
        }
        return image;
    }

    uint32_t word(const std::vector<uint8_t>& bytes, size_t at)
    {
        uint32_t value;
        std::memcpy(&value, bytes.data() + at, 4);
        return value;
    }

} // namespace

TEST_CASE("what is written is read back, for every format, with all its levels")
{
    for (const Rhi::Format format : {Rhi::Format::Astc4x4Srgb, Rhi::Format::Astc4x4Unorm, Rhi::Format::Astc6x6Srgb, Rhi::Format::Astc6x6Unorm}) {
        for (const auto& [w, h, levels] : {std::tuple{64u, 32u, 7u}, std::tuple{100u, 60u, 7u}, std::tuple{5u, 3u, 3u}, std::tuple{1u, 1u, 1u}}) {
            const CompressedImage in = sample(format, w, h, levels);
            const CompressedImage out = parseKtx2(writeKtx2(in));
            CHECK(out.format == format);
            CHECK(out.width == w);
            CHECK(out.height == h);
            CHECK(out.levels == in.levels);
            CHECK(out.data == in.data);
        }
    }
}

TEST_CASE("the file follows the specification: the identifier, the Vulkan format, level data from the smallest, aligned to 16, and a data format descriptor")
{
    const CompressedImage in = sample(Rhi::Format::Astc4x4Srgb, 16, 16, 5);
    const std::vector<uint8_t> file = writeKtx2(in);
    CHECK(std::memcmp(file.data(), "\xAB" "KTX 20\xBB\r\n\x1A\n", 12) == 0);
    CHECK(word(file, 12) == 158);   // VK_FORMAT_ASTC_4x4_SRGB_BLOCK
    CHECK(word(file, 16) == 1);     // typeSize
    CHECK(word(file, 20) == 16);    // width
    CHECK(word(file, 40) == 5);     // levelCount
    CHECK(word(file, 44) == 0);     // no supercompression
    const uint32_t dfdOffset = word(file, 48);
    const uint32_t dfdLength = word(file, 52);
    CHECK(dfdLength == 44);
    CHECK(word(file, dfdOffset) == 44);
    CHECK((word(file, dfdOffset + 12) & 0xFF) == 162);          // the ASTC colour model
    CHECK(((word(file, dfdOffset + 12) >> 16) & 0xFF) == 2);    // sRGB
    CHECK((word(file, dfdOffset + 20) & 0xFF) == 16);           // 16 bytes a block
    uint64_t previous = ~0ull;
    for (uint32_t level = 0; level < 5; ++level) {
        uint64_t offset, length;
        std::memcpy(&offset, file.data() + 80 + level * 24, 8);
        std::memcpy(&length, file.data() + 80 + level * 24 + 8, 8);
        CHECK(offset % 16 == 0);
        CHECK(length == in.levels[level]);
        CHECK(offset < previous); // level 0 is the last in the file: they are stored smallest first
        previous = offset;
    }
    CHECK(parseKtx2(file).data == in.data);
}

TEST_CASE("a linear format says so in the descriptor")
{
    const std::vector<uint8_t> file = writeKtx2(sample(Rhi::Format::Astc6x6Unorm, 12, 12, 2));
    const uint32_t dfdOffset = word(file, 48);
    CHECK(((word(file, dfdOffset + 12) >> 16) & 0xFF) == 1);
    CHECK((word(file, dfdOffset + 16) & 0xFFFF) == (5 | (5 << 8))); // a 6 by 6 block, less one
}

TEST_CASE("an image that is not consistent is not written")
{
    CompressedImage image = sample(Rhi::Format::Astc4x4Srgb, 8, 8, 2);
    CompressedImage wrongFormat = image;
    wrongFormat.format = Rhi::Format::Rgba8Srgb;
    CHECK_THROWS_AS(static_cast<void>(writeKtx2(wrongFormat)), std::invalid_argument);
    CompressedImage wrongLevel = image;
    wrongLevel.levels[1] += 16;
    CHECK_THROWS_AS(static_cast<void>(writeKtx2(wrongLevel)), std::invalid_argument);
    CompressedImage extra = image;
    extra.data.push_back(0);
    CHECK_THROWS_AS(static_cast<void>(writeKtx2(extra)), std::invalid_argument);
    CompressedImage none = image;
    none.levels.clear();
    CHECK_THROWS_AS(static_cast<void>(writeKtx2(none)), std::invalid_argument);
}

TEST_CASE("damaged files are refused, each with a reason, and none is read past its end")
{
    const std::vector<uint8_t> good = writeKtx2(sample(Rhi::Format::Astc4x4Srgb, 16, 16, 5));
    CHECK_THROWS_WITH_AS(static_cast<void>(parseKtx2({})), doctest::Contains("not a KTX2"), std::runtime_error);
    std::vector<uint8_t> bad = good;
    bad[0] = 0;
    CHECK_THROWS_WITH_AS(static_cast<void>(parseKtx2(bad)), doctest::Contains("not a KTX2"), std::runtime_error);

    bad = good;
    bad[12] = 37; // VK_FORMAT_R8G8B8A8_UNORM
    CHECK_THROWS_WITH_AS(static_cast<void>(parseKtx2(bad)), doctest::Contains("not one of ASTC"), std::runtime_error);
    bad = good;
    bad[44] = 1; // BasisLZ
    CHECK_THROWS_WITH_AS(static_cast<void>(parseKtx2(bad)), doctest::Contains("supercompression"), std::runtime_error);
    bad = good;
    bad[40] = 0; // no levels
    CHECK_THROWS_WITH_AS(static_cast<void>(parseKtx2(bad)), doctest::Contains("levelCount"), std::runtime_error);
    bad = good;
    bad[36] = 6; // a cube map
    CHECK_THROWS_WITH_AS(static_cast<void>(parseKtx2(bad)), doctest::Contains("flat"), std::runtime_error);
    bad = good;
    bad[20] = 0;
    bad[21] = 0; // no width
    CHECK_THROWS_WITH_AS(static_cast<void>(parseKtx2(bad)), doctest::Contains("no size"), std::runtime_error);
    bad = good;
    bad[88] ^= 0xFF; // the length of level 0 is wrong
    CHECK_THROWS_WITH_AS(static_cast<void>(parseKtx2(bad)), doctest::Contains("level 0"), std::runtime_error);

    // Every cut of the file is refused, never read past its end.
    for (size_t cut = 0; cut < good.size(); cut += 7) {
        std::vector<uint8_t> shorter(good.begin(), good.begin() + static_cast<std::ptrdiff_t>(cut));
        CHECK_THROWS_AS(static_cast<void>(parseKtx2(shorter)), std::runtime_error);
    }
}

TEST_CASE("a file is read from disk, and the compressed copy next to a picture is found only when it is there")
{
    const std::filesystem::path directory = std::filesystem::temp_directory_path() / "lens_ktx2_test";
    std::filesystem::create_directories(directory);
    const std::filesystem::path picture = directory / "wall.jpg";
    CHECK(compressedSibling(picture).empty());
    const CompressedImage in = sample(Rhi::Format::Astc6x6Srgb, 48, 48, 6);
    const std::vector<uint8_t> bytes = writeKtx2(in);
    {
        std::ofstream file(directory / "wall.ktx2", std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    CHECK(compressedSibling(picture) == directory / "wall.ktx2");
    CHECK(loadKtx2(directory / "wall.ktx2").data == in.data);
    CHECK_THROWS_WITH_AS(static_cast<void>(loadKtx2(directory / "none.ktx2")), doctest::Contains("Failed to open"), std::runtime_error);
    std::filesystem::remove_all(directory);
}

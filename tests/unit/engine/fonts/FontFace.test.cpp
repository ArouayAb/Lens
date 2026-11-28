// Tests of FontFace: a font file that was read and checked.
#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>
#include "engine/fonts/FontFace.hpp"
#include "data/TestResources.hpp"

using namespace Lens::Internal;
using namespace LensTest;

namespace {

    std::vector<unsigned char> bytesOf(const std::filesystem::path& path)
    {
        std::ifstream file(path, std::ios::binary);
        return std::vector<unsigned char>((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    }

    const std::filesystem::path fontFile = std::filesystem::path(LENS_RESOURCE_DIR) / "fonts" / "RobotoMono-Regular.ttf";

} // namespace

TEST_CASE("the font of the library is one font for the whole program, and can be baked")
{
    const auto first = FontFace::builtIn();
    CHECK(first == FontFace::builtIn());
    CHECK(first->name() == "Roboto Mono");
    CHECK(first->data() != nullptr);
}

TEST_CASE("a font made from a file's bytes is checked, and has an id of its own")
{
    const auto loaded = FontFace::fromBytes(bytesOf(fontFile), "mine");
    REQUIRE(loaded != nullptr);
    CHECK(loaded->name() == "mine");
    CHECK(loaded->id() != FontFace::builtIn()->id());
    CHECK(FontFace::fromBytes(bytesOf(fontFile), "again")->id() != loaded->id()); // never used again, not even for the same file

    const auto fromFile = FontFace::fromFile(fontFile);
    CHECK(fromFile->name() == "RobotoMono-Regular"); // named after the file
}

TEST_CASE("bytes that are not a font, an empty file and a missing file are refused with a message that names the font")
{
    CHECK_THROWS_WITH_AS(static_cast<void>(FontFace::fromBytes(std::vector<unsigned char>(100, 7), "junk")), doctest::Contains("junk"), std::runtime_error);
    CHECK_THROWS_WITH_AS(static_cast<void>(FontFace::fromBytes({}, "empty")), doctest::Contains("empty"), std::runtime_error);
    CHECK_THROWS_WITH_AS(static_cast<void>(FontFace::fromFile("/definitely/not/here.ttf")), doctest::Contains("/definitely/not/here.ttf"), std::runtime_error);

    // A font that was cut short is not a font either.
    std::vector<unsigned char> cut = bytesOf(fontFile);
    cut.resize(40);
    CHECK_THROWS_AS(static_cast<void>(FontFace::fromBytes(std::move(cut), "cut")), std::runtime_error);
}

TEST_CASE("a font whose table directory is damaged is refused: a table past the end, a missing table, a list of tables that is cut short")
{
    const std::vector<unsigned char> good = bytesOf(fontFile);
    REQUIRE(good.size() > 1000);
    const size_t tables = (static_cast<size_t>(good[4]) << 8) | good[5];
    REQUIRE(tables > 5);

    // A table that says it is longer than the file.
    std::vector<unsigned char> long_ = good;
    for (int i = 0; i < 4; ++i) long_[12 + 12 + static_cast<size_t>(i)] = 0xFF; // the length of the first table
    CHECK_THROWS_WITH_AS(static_cast<void>(FontFace::fromBytes(long_, "long")), doctest::Contains("past the end"), std::runtime_error);

    // The tables that letters need are named in the directory: change the name of one.
    std::vector<unsigned char> missing = good;
    for (size_t i = 0; i < tables; ++i) {
        unsigned char* record = missing.data() + 12 + i * 16;
        if (std::string(reinterpret_cast<const char*>(record), 4) == "cmap") record[0] = 'x';
    }
    CHECK_THROWS_WITH_AS(static_cast<void>(FontFace::fromBytes(missing, "missing")), doctest::Contains("missing"), std::runtime_error);

    // More tables than the file has room to list.
    std::vector<unsigned char> many = good;
    many[4] = 0xFF;
    many[5] = 0xFF;
    CHECK_THROWS_WITH_AS(static_cast<void>(FontFace::fromBytes(many, "many")), doctest::Contains("cut short"), std::runtime_error);
}

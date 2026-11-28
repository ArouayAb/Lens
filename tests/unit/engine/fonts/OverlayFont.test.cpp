// Tests of OverlayFont: the font of the developer overlay (Roboto Mono, embedded in the library), drawn at one size into a texture atlas.
#include <doctest/doctest.h>

#include "engine/overlay/OverlayContent.hpp"
#include <stdexcept>
#include "engine/fonts/OverlayFont.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("the overlay font is baked at the size that was asked for")
{
    const OverlayFont small(12);
    const OverlayFont large(24);

    CHECK(small.pixelHeight() == 12);
    CHECK(small.advance() > 4.0f);                  // a letter is several pixels wide
    CHECK(large.advance() > small.advance() * 1.8f); // and twice the height means about twice the width
    CHECK(small.lineHeight() >= 12.0f);             // a line is at least as tall as the letters
    CHECK(small.ascent() > 0.0f);
    CHECK(small.ascent() < small.lineHeight());
    CHECK_THROWS_AS(OverlayFont(2), std::invalid_argument);
}

TEST_CASE("the overlay font is monospace and has every plain ASCII character")
{
    const OverlayFont font(16);
    for (int code = 32; code <= 126; ++code) {
        REQUIRE(font.glyph(static_cast<char>(code)) != nullptr);
    }
    CHECK(font.glyph('\xE9') == nullptr); // e with an accent is not in the baked range
    CHECK(font.glyph('\n') == nullptr);

    const float width = font.glyph('W')->advance;
    CHECK(font.glyph('i')->advance == doctest::Approx(width));
    CHECK(font.glyph('.')->advance == doctest::Approx(width));
    CHECK(font.advance() == doctest::Approx(width));
    CHECK(font.textWidth("abcde") == doctest::Approx(5.0f * width));
}

TEST_CASE("the font atlas holds smooth letter pictures and a solid block")
{
    const OverlayFont font(20);
    const ImageData& atlas = font.atlas();
    REQUIRE(atlas.width == atlas.height);
    REQUIRE(atlas.pixels.size() == static_cast<size_t>(atlas.width) * atlas.height * 4);

    const auto alphaAt = [&](int x, int y) { return atlas.pixels[(static_cast<size_t>(y) * atlas.width + static_cast<size_t>(x)) * 4 + 3]; };
    const auto colorAt = [&](int x, int y) { return atlas.pixels[(static_cast<size_t>(y) * atlas.width + static_cast<size_t>(x)) * 4]; };

    // A letter has pixels, and an anti-aliased one has edge pixels between fully off and fully on.
    const BakedGlyph& letter = *font.glyph('O');
    int covered = 0;
    int partial = 0;
    for (int y = static_cast<int>(letter.y0); y < static_cast<int>(letter.y1); ++y) {
        for (int x = static_cast<int>(letter.x0); x < static_cast<int>(letter.x1); ++x) {
            if (alphaAt(x, y) > 0) ++covered;
            if (alphaAt(x, y) > 20 && alphaAt(x, y) < 235) ++partial;
            CHECK(colorAt(x, y) == 255); // the colour is white; the alpha channel carries the shape
        }
    }
    CHECK(covered > 20);
    CHECK(partial > 4);

    // A space draws nothing.
    const BakedGlyph& space = *font.glyph(' ');
    CHECK((space.x1 - space.x0) * (space.y1 - space.y0) <= 1.0f);

    // The solid block in the corner is fully opaque.
    const BakedGlyph solid = font.solid();
    for (int y = static_cast<int>(solid.y0); y < static_cast<int>(solid.y1); ++y) {
        for (int x = static_cast<int>(solid.x0); x < static_cast<int>(solid.x1); ++x) CHECK(alphaAt(x, y) == 255);
    }
}

TEST_CASE("a font can be baked from any face, has an id of its own, and a size that is too small or a missing face is refused")
{
    const auto face = FontFace::builtIn();
    const OverlayFont first(face, 18);
    const OverlayFont second(face, 18);
    CHECK(first.face() == face);
    CHECK(first.id() != second.id()); // two bakes are two fonts, even of the same size
    CHECK(first.advance() == doctest::Approx(OverlayFont(18).advance()));
    CHECK_THROWS_AS(OverlayFont(face, 3), std::invalid_argument);
    CHECK_THROWS_AS(OverlayFont(std::shared_ptr<const FontFace>{}, 16), std::invalid_argument);
}

TEST_CASE("the width of a text adds up the advances of its characters, and a character without a picture counts as a 0")
{
    const OverlayFont font(16);
    CHECK(font.textWidth("") == 0.0f);
    CHECK(font.textWidth("a") == doctest::Approx(font.glyph('a')->advance));
    CHECK(font.textWidth("a\xE9") == doctest::Approx(font.glyph('a')->advance + font.advance())); // e with an accent: not in the font
    CHECK(font.textWidth("ab") == doctest::Approx(font.glyph('a')->advance + font.glyph('b')->advance));
}

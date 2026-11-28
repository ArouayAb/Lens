// Tests of FontBank: the baked fonts, by font and size.
#include <doctest/doctest.h>

#include <filesystem>
#include "engine/fonts/FontBank.hpp"
#include "data/TestResources.hpp"

using namespace Lens::Internal;

TEST_CASE("a font is baked at a size once, and the same one comes back")
{
    FontBank bank;
    const auto face = FontFace::builtIn();
    const OverlayFont& first = bank.font(face, 20);
    CHECK(first.pixelHeight() == 20);
    CHECK(&bank.font(face, 20) == &first);
    CHECK(bank.size() == 1);
    CHECK(&bank.font(face, 24) != &first);
    CHECK(bank.size() == 2);
}

TEST_CASE("a size that cannot be baked is brought into what can")
{
    FontBank bank;
    CHECK(FontBank::clampHeight(1) == FontBank::smallestHeight);
    CHECK(FontBank::clampHeight(100000) == FontBank::largestHeight);
    CHECK(bank.font(FontFace::builtIn(), 0).pixelHeight() == FontBank::smallestHeight);
    CHECK(bank.font(FontFace::builtIn(), 5000).pixelHeight() == FontBank::largestHeight);
}

TEST_CASE("fonts that were not used for a while go when there are too many, and the ones in use stay")
{
    FontBank bank;
    const auto face = FontFace::builtIn();
    for (int height = 10; height < 10 + static_cast<int>(FontBank::keepAtMost) + 8; ++height) bank.font(face, height);
    CHECK(bank.size() == FontBank::keepAtMost + 8);

    bank.nextFrame(); // all of them were used in the frame that ended...
    CHECK(bank.size() == FontBank::keepAtMost + 8);

    const int kept = 10 + 3;
    bank.font(face, kept); // ...and only one is used in the next
    bank.nextFrame();
    CHECK(bank.size() == FontBank::keepAtMost);
    const OverlayFont& again = bank.font(face, kept);
    CHECK(again.pixelHeight() == kept);
    CHECK(bank.size() == FontBank::keepAtMost); // still there, not baked again
}

TEST_CASE("two fonts of the same size are two entries, and each remembers its face")
{
    FontBank bank;
    const auto builtIn = FontFace::builtIn();
    const auto loaded = FontFace::fromFile(std::filesystem::path(LENS_RESOURCE_DIR) / "fonts" / "RobotoMono-Regular.ttf");
    const OverlayFont& a = bank.font(builtIn, 16);
    const OverlayFont& b = bank.font(loaded, 16);
    CHECK(&a != &b);
    CHECK(bank.size() == 2);
    CHECK(a.face() == builtIn);
    CHECK(b.face() == loaded);
    CHECK(a.id() != b.id());
}

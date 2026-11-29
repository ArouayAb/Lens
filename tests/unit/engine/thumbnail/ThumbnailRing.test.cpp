// Tests of ThumbnailRing: the byte-capped ring of frame thumbnails (oldest dropped first, frames in rising order with gaps allowed, copies for the analysis), and the mean brightness of one thumbnail.
#include <doctest/doctest.h>

#include <vector>
#include "engine/thumbnail/ThumbnailRing.hpp"

using namespace Lens::Internal;

namespace {

    // A thumbnail whose every byte is `value`.
    std::vector<uint8_t> flat(uint8_t value) { return std::vector<uint8_t>(thumbnailBytes, value); }

} // namespace

TEST_CASE("a thumbnail is about 9 KB and the ring holds as many as fit in its bytes")
{
    CHECK(thumbnailBytes == 64u * 36u * 4u);
    ThumbnailRing ring(3 * thumbnailBytes + 100);
    CHECK(ring.capacityFrames() == 3);
    CHECK(ring.empty());
    CHECK(ring.bytesUsed() == 0);
}

TEST_CASE("the oldest frames go when the ring is full, and the frames kept are the newest")
{
    ThumbnailRing ring(3 * thumbnailBytes);
    for (uint64_t frame = 10; frame < 15; ++frame) CHECK(ring.add(frame, flat(static_cast<uint8_t>(frame))));
    CHECK(ring.size() == 3);
    CHECK(ring.oldest() == 12);
    CHECK(ring.newest() == 14);
    CHECK(ring.bytesUsed() == 3 * thumbnailBytes);
    CHECK(ring.pixels(10).empty());
    REQUIRE(ring.pixels(13).size() == thumbnailBytes);
    CHECK(ring.pixels(13)[0] == 13);
}

TEST_CASE("a frame that is not newer than the newest is refused, and a thumbnail of the wrong size too")
{
    ThumbnailRing ring(4 * thumbnailBytes);
    CHECK(ring.add(5, flat(1)));
    CHECK_FALSE(ring.add(5, flat(2)));
    CHECK_FALSE(ring.add(4, flat(2)));
    CHECK_FALSE(ring.add(6, std::vector<uint8_t>(thumbnailBytes - 1, 0)));
    CHECK(ring.size() == 1);
    CHECK(ring.pixels(5)[0] == 1);
}

TEST_CASE("frames may have gaps, and a lookup of a gap finds nothing")
{
    ThumbnailRing ring(8 * thumbnailBytes);
    for (const uint64_t frame : {1u, 2u, 5u, 9u}) ring.add(frame, flat(static_cast<uint8_t>(frame)));
    CHECK(ring.pixels(3).empty());
    CHECK(ring.pixels(9)[0] == 9);
    CHECK(ring.pixels(10).empty());
}

TEST_CASE("a snapshot is a copy of the frames in a range, in order, and an empty range or ring gives nothing")
{
    ThumbnailRing ring(8 * thumbnailBytes);
    CHECK(ring.snapshot(0, 100).frames.empty());
    for (const uint64_t frame : {1u, 2u, 5u, 9u}) ring.add(frame, flat(static_cast<uint8_t>(frame)));
    const ThumbnailRing::Snapshot some = ring.snapshot(2, 8);
    REQUIRE(some.frames.size() == 2);
    CHECK(some.frames[0] == 2);
    CHECK(some.frames[1] == 5);
    REQUIRE(some.pixels.size() == 2 * thumbnailBytes);
    CHECK(some.pixels[0] == 2);
    CHECK(some.pixels[thumbnailBytes] == 5);
    CHECK(ring.snapshot(6, 8).frames.empty());
    CHECK(ring.snapshot(8, 2).frames.empty());
    ring.add(10, flat(10));
    CHECK(some.pixels[0] == 2); // the copy does not change when the ring does
}

TEST_CASE("a snapshot of a ring that wrapped still reads the frames in order")
{
    ThumbnailRing ring(3 * thumbnailBytes);
    for (uint64_t frame = 1; frame <= 7; ++frame) ring.add(frame, flat(static_cast<uint8_t>(frame)));
    const ThumbnailRing::Snapshot all = ring.snapshot(0, 100);
    REQUIRE(all.frames.size() == 3);
    CHECK(all.frames[0] == 5);
    CHECK(all.frames[2] == 7);
    CHECK(all.pixels[2 * thumbnailBytes] == 7);
}

TEST_CASE("the mean brightness of a thumbnail is the luma of its encoded values, 0 for nothing")
{
    CHECK(thumbnailMeanLuma({}) == doctest::Approx(0.0));
    std::vector<uint8_t> white(thumbnailBytes, 255);
    CHECK(thumbnailMeanLuma(white) == doctest::Approx(1.0));
    std::vector<uint8_t> black(thumbnailBytes, 0);
    CHECK(thumbnailMeanLuma(black) == doctest::Approx(0.0));
    std::vector<uint8_t> green(thumbnailBytes, 0);
    for (size_t at = 1; at < green.size(); at += 4) green[at] = 255;
    CHECK(thumbnailMeanLuma(green) == doctest::Approx(0.7152).epsilon(0.001)); // Rec. 709
}

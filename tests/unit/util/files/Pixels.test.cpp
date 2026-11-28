// Tests of Pixels.hpp: how big a picture is in bytes.
#include <doctest/doctest.h>

#include <cstdint>
#include "util/files/Pixels.hpp"

using namespace Lens::Internal;

TEST_CASE("a picture takes four bytes for every pixel")
{
    CHECK(bytesPerPixel == 4);
    CHECK(rgbaByteCount(1, 1) == 4);
    CHECK(rgbaByteCount(320, 180) == 320u * 180u * 4u);
    CHECK(rgbaByteCount(0, 100) == 0);
}

TEST_CASE("the size of a very large picture does not overflow 32 bits")
{
    CHECK(rgbaByteCount(65536, 65536) == 17179869184ull); // 16 GiB: more than a 32-bit number holds
}

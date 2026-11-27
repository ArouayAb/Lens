// Tests of Resources: the descriptions of buffers, textures and pipelines.
#include <doctest/doctest.h>

#include "rhi/Resources.hpp"

using namespace Lens;

TEST_CASE("a full mip chain halves the picture down to one pixel")
{
    CHECK(Rhi::fullMipChain(1, 1) == 1);
    CHECK(Rhi::fullMipChain(2, 2) == 2);
    CHECK(Rhi::fullMipChain(256, 256) == 9);
    CHECK(Rhi::fullMipChain(100, 37) == 7);   // 100, 50, 25, 12, 6, 3, 1
    CHECK(Rhi::fullMipChain(1, 1024) == 11);  // decided by the larger side
    CHECK(Rhi::fullMipChain(1024, 1) == 11);
    CHECK(Rhi::fullMipChain(3, 3) == 2);      // 3, 1
}

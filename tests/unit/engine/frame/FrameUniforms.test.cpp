// Tests of FrameUniforms: data that is the same for every object in a frame.
#include <doctest/doctest.h>

#include "engine/frame/FrameUniforms.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("the frame uniforms have the size and layout the shader expects")
{
    CHECK(sizeof(FrameUniforms) == 944 + 48 * 128 + 2304 + 80);
    CHECK(maxPointLights == 128);
    CHECK(sizeof(LightTileData) == 2304);                    // 16 by 9 tiles of 128 bits: a mask holds every light, so no tile can overflow
    CHECK(sizeof(FrameUniforms) <= 16384); // the smallest a uniform block may be on any GPU
    CHECK(offsetof(FrameUniforms, lightViewProjection) == 192); // the sun's shadow map: a matrix for each of its cascades...
    CHECK(offsetof(FrameUniforms, cascadeSplits) == 448);       // ...where each ends and how it is laid out in the map...
    CHECK(offsetof(FrameUniforms, shadowParams) == 608);        // ...and how many there are
    CHECK(offsetof(FrameUniforms, probeMin) == 864);                // the light probes: the corner, the size and the counts
    CHECK(offsetof(FrameUniforms, fogColor) == 912);                // the fog: a colour and three numbers
    CHECK(offsetof(FrameUniforms, pointLights) == 944);
    CHECK(offsetof(FrameUniforms, lightTiles) == 944 + 48 * 128);          // the masks of lights of each tile of the picture: 16 bytes a tile, 144 tiles
    CHECK(offsetof(FrameUniforms, previousViewProjection) == 944 + 48 * 128 + 2304);      // where things were last frame, and the shift of this frame's projection (the velocity)
    CHECK(offsetof(FrameUniforms, motionParams) == 944 + 48 * 128 + 2304 + 64);
}

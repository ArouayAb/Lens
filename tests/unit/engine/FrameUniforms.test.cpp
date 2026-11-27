// Tests of FrameUniforms: data that is the same for every object in a frame.
#include <doctest/doctest.h>

#include "engine/FrameUniforms.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("the frame uniforms have the size and layout the shader expects")
{
    CHECK(sizeof(FrameUniforms) == 512 + 32 * 16);
    CHECK(maxPointLights == 16);
    CHECK(offsetof(FrameUniforms, lightViewProjection) == 192); // the sun's shadow map: a matrix...
    CHECK(offsetof(FrameUniforms, shadowParams) == 256);        // ...and four numbers about it
    CHECK(offsetof(FrameUniforms, pointLights) == 512);
}

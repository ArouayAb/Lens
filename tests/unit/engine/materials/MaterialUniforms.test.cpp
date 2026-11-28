// Tests of MaterialUniforms: the numbers of a material as the shader reads them.
#include <doctest/doctest.h>

#include <cstddef>
#include <lens/assets/Assets.hpp>
#include "engine/materials/MaterialUniforms.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("the block is four vec4s, with each group where the shader's std140 layout puts it")
{
    CHECK(sizeof(MaterialUniforms) == 64);
    CHECK(offsetof(MaterialUniforms, baseColor) == 0);
    CHECK(offsetof(MaterialUniforms, emissive) == 16);
    CHECK(offsetof(MaterialUniforms, normalScale) == 28); // fills the fourth float of the emissive group
    CHECK(offsetof(MaterialUniforms, metallic) == 32);
    CHECK(offsetof(MaterialUniforms, roughness) == 36);
    CHECK(offsetof(MaterialUniforms, occlusionStrength) == 40);
    CHECK(offsetof(MaterialUniforms, alphaCutoff) == 44);
    CHECK(offsetof(MaterialUniforms, alphaMode) == 48);
}

TEST_CASE("the alpha mode numbers are the ones mesh.frag tests for")
{
    // The shader compares the mode with 1 (mask) and 2 (blend); the numbers come from the enum, so the enum must not be reordered.
    CHECK(static_cast<uint32_t>(AlphaMode::Opaque) == 0);
    CHECK(static_cast<uint32_t>(AlphaMode::Mask) == 1);
    CHECK(static_cast<uint32_t>(AlphaMode::Blend) == 2);
}

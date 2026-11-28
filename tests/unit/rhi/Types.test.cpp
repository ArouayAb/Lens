// Tests of Types: the small types and helpers every backend shares.
#include <doctest/doctest.h>

#include "rhi/Types.hpp"

using namespace Lens::Rhi;

TEST_CASE("an extent compares by both sides")
{
    CHECK(Extent{4, 3} == Extent{4, 3});
    CHECK_FALSE(Extent{4, 3} == Extent{3, 4});
    CHECK(Extent{}.width == 0);
}

TEST_CASE("every kind of vertex data has the size of its floats and bytes")
{
    CHECK(vertexFormatSize(VertexFormat::Float2) == 8);
    CHECK(vertexFormatSize(VertexFormat::Float3) == 12);
    CHECK(vertexFormatSize(VertexFormat::Float4) == 16);
    CHECK(vertexFormatSize(VertexFormat::UByte4Norm) == 4);
}

TEST_CASE("each pacing mode has a bit of its own")
{
    CHECK(vsyncBit(VsyncMode::Off) == 1u);
    CHECK(vsyncBit(VsyncMode::On) == 2u);
    CHECK(vsyncBit(VsyncMode::LowLatency) == 4u);
    CHECK((vsyncBit(VsyncMode::On) | vsyncBit(VsyncMode::Off)) == 3u);
}

TEST_CASE("usage and stage flags combine and can be tested")
{
    const BufferUsage both = BufferUsage::Vertex | BufferUsage::Uniform;
    CHECK(hasFlag(both, BufferUsage::Vertex));
    CHECK(hasFlag(both, BufferUsage::Uniform));
    CHECK_FALSE(hasFlag(both, BufferUsage::Index));

    const ShaderStage stages = ShaderStage::Vertex | ShaderStage::Fragment;
    CHECK(hasFlag(stages, ShaderStage::Vertex));
    CHECK(hasFlag(stages, ShaderStage::Fragment));
    CHECK_FALSE(hasFlag(ShaderStage::Vertex, ShaderStage::Fragment));
}

TEST_CASE("the defaults are the common cases: a colour format, triangles, no blending")
{
    CHECK(Format::Undefined != Format::Rgba8Srgb);
    CHECK(BlendMode::None != BlendMode::Alpha);
    CHECK(Topology::Triangles != Topology::Lines);
    CHECK(CullMode::None != CullMode::Back);
}

TEST_CASE("the compressed formats are blocks of 16 bytes, 4 by 4 or 6 by 6 pixels, and a level takes whole blocks")
{
    for (const Format format : {Format::Astc4x4Srgb, Format::Astc4x4Unorm}) {
        CHECK(isCompressed(format));
        CHECK(blockWidth(format) == 4);
        CHECK(blockBytes(format) == 16);
        CHECK(levelBytes(format, 8, 8) == 4 * 16);
        CHECK(levelBytes(format, 9, 8) == 3 * 2 * 16); // a partial block is a whole one
        CHECK(levelBytes(format, 1, 1) == 16);
    }
    for (const Format format : {Format::Astc6x6Srgb, Format::Astc6x6Unorm}) {
        CHECK(isCompressed(format));
        CHECK(blockWidth(format) == 6);
        CHECK(levelBytes(format, 12, 12) == 4 * 16);
        CHECK(levelBytes(format, 13, 6) == 3 * 1 * 16);
    }
    CHECK_FALSE(isCompressed(Format::Rgba8Srgb));
    CHECK_FALSE(isCompressed(Format::Depth32Float));
    CHECK(blockWidth(Format::Rgba8Srgb) == 1);
    CHECK(levelBytes(Format::Rgba8Srgb, 5, 3) == 5 * 3 * 4);
    CHECK(levelBytes(Format::Rgba16Float, 2, 2) == 2 * 2 * 8);
    CHECK(levelBytes(Format::Undefined, 2, 2) == 0);
}

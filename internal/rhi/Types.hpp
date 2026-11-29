#pragma once

#include <cstdint>

namespace Lens::Rhi {

    struct Extent {
        uint32_t width{0};
        uint32_t height{0};

        friend constexpr bool operator==(const Extent&, const Extent&) = default;
    };

    // Pixel formats. Only the ones the engine uses; every graphics API has an equivalent for each.
    enum class Format {
        Undefined,
        Rgba8Srgb,    // colour textures: stored as sRGB, converted to linear when sampled
        Rgba8Unorm,   // data textures and render targets
        Bgra8Srgb,    // what window surfaces on many platforms prefer
        Rg16Float,    // two 16-bit floating-point numbers per pixel (a velocity): only for render textures
        Rgba16Float, // four 16-bit floating-point numbers per pixel: values above 1 are kept (HDR); the format of the scene before tone mapping
        Depth32Float, // depth buffer
        // Block-compressed formats: the picture is stored in blocks of pixels, each a fixed number of bytes (a quarter to a ninth of RGBA8). Only for textures made from files that were
        // compressed ahead of time (see CompressedTextureDesc); never a render target. The 6x6 blocks are 0.44 bytes a pixel, the 4x4 blocks 1.
        Astc4x4Srgb,
        Astc4x4Unorm,
        Astc6x6Srgb,
        Astc6x6Unorm,
    };

    [[nodiscard]] constexpr bool isCompressed(Format format) noexcept
    {
        return format == Format::Astc4x4Srgb || format == Format::Astc4x4Unorm || format == Format::Astc6x6Srgb || format == Format::Astc6x6Unorm;
    }

    // The size of a block of a compressed format, in pixels (1 for the others), and its size in bytes (the bytes of one pixel for the others).
    [[nodiscard]] constexpr uint32_t blockWidth(Format format) noexcept
    {
        switch (format) {
            case Format::Astc4x4Srgb: case Format::Astc4x4Unorm: return 4;
            case Format::Astc6x6Srgb: case Format::Astc6x6Unorm: return 6;
            default: return 1;
        }
    }
    [[nodiscard]] constexpr uint32_t blockBytes(Format format) noexcept
    {
        switch (format) {
            case Format::Astc4x4Srgb: case Format::Astc4x4Unorm: case Format::Astc6x6Srgb: case Format::Astc6x6Unorm: return 16; // every ASTC block is 128 bits
            case Format::Rgba16Float: return 8;
            case Format::Undefined: return 0;
            default: return 4;
        }
    }

    // How many bytes one mip level of the given size takes in the format: whole blocks, so a level smaller than a block still takes one.
    [[nodiscard]] constexpr uint64_t levelBytes(Format format, uint32_t width, uint32_t height) noexcept
    {
        const uint32_t block = blockWidth(format);
        const uint64_t across = (static_cast<uint64_t>(width) + block - 1) / block;
        const uint64_t down = (static_cast<uint64_t>(height) + block - 1) / block;
        return across * down * blockBytes(format);
    }

    // How many bytes a pixel of the format takes.
    [[nodiscard]] constexpr uint32_t bytesPerPixel(Format format) noexcept
    {
        switch (format) {
            case Format::Rgba16Float: return 8;
            case Format::Undefined: return 0;
            case Format::Astc4x4Srgb: case Format::Astc4x4Unorm: case Format::Astc6x6Srgb: case Format::Astc6x6Unorm: return 0; // not a size per pixel: see levelBytes
            default: return 4; // the 8-bit colours, two 16-bit floats, and the 32-bit depth
        }
    }

    enum class BufferUsage : uint32_t { Vertex = 1, Index = 2, Uniform = 4 };
    enum class ShaderStage : uint32_t { Vertex = 1, Fragment = 2 };

    // Where a buffer lives. GpuOnly is fastest to read for the GPU but can only be filled when created.
    // CpuWritable can be rewritten any time from the CPU (uniforms that change every frame).
    // CpuReadable is for results: the GPU fills it (CommandList::copyToBuffer) and the CPU reads it back once the frame that wrote it has finished.
    enum class MemoryKind { GpuOnly, CpuWritable, CpuReadable };

    enum class BindingType { UniformBuffer, SampledTexture };

    // The kinds of per-vertex data a shader can read.
    enum class VertexFormat { Float2, Float3, Float4, UByte4Norm /* four bytes read as 0..1 numbers, for colours */ };
    [[nodiscard]] constexpr uint32_t vertexFormatSize(VertexFormat format) noexcept
    {
        switch (format) {
            case VertexFormat::Float2: return 8;
            case VertexFormat::Float3: return 12;
            case VertexFormat::Float4: return 16;
            case VertexFormat::UByte4Norm: return 4;
        }
        return 0;
    }

    // How a pixel that is drawn mixes with what is already there. Alpha: by the pixel's own alpha (text, panels).
    // How a pixel that is drawn mixes with what is there: None replaces it, Alpha puts it over (new * alpha + old * (1 - alpha)), Additive adds its light to it (new * alpha + old: fire, sparks,
    // glows, which need no sorting because adding is the same in any order).
    enum class BlendMode { None, Alpha, Additive };

    // What the vertices of a draw make: every three a triangle, or every two a line.
    enum class Topology { Triangles, Lines };

    // How a texture is read between its pixels (filter) and outside of 0..1 (wrap).
    enum class FilterMode { Nearest, Linear };
    enum class WrapMode { Repeat, ClampToEdge, MirroredRepeat };
    enum class CullMode { None, Back };

    enum class BackendKind { Vulkan, Null };

    // How a window is paced. Off shows frames as soon as they are drawn (fastest, may tear), On waits for the
    // display (classic vsync), LowLatency also syncs to the display but always shows the newest finished frame.
    // Not every GPU and window system offers all of them; a target says which it supports.
    enum class VsyncMode : uint32_t { Off = 0, On = 1, LowLatency = 2 };
    [[nodiscard]] constexpr uint32_t vsyncBit(VsyncMode mode) noexcept { return 1u << static_cast<uint32_t>(mode); }

    // Combining flag enums with | and testing them.
#define LENS_RHI_FLAGS(Enum)                                                                              \
    constexpr Enum operator|(Enum a, Enum b) noexcept                                                     \
    {                                                                                                     \
        return static_cast<Enum>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));                    \
    }                                                                                                     \
    constexpr bool hasFlag(Enum value, Enum flag) noexcept                                                \
    {                                                                                                     \
        return (static_cast<uint32_t>(value) & static_cast<uint32_t>(flag)) != 0;                         \
    }
    LENS_RHI_FLAGS(BufferUsage)
    LENS_RHI_FLAGS(ShaderStage)
#undef LENS_RHI_FLAGS

} // Lens::Rhi

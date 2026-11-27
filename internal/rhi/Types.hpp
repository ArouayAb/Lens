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
    };

    // How many bytes a pixel of the format takes.
    [[nodiscard]] constexpr uint32_t bytesPerPixel(Format format) noexcept
    {
        switch (format) {
            case Format::Rgba16Float: return 8;
            case Format::Undefined: return 0;
            default: return 4; // the 8-bit colours, two 16-bit floats, and the 32-bit depth
        }
    }

    enum class BufferUsage : uint32_t { Vertex = 1, Index = 2, Uniform = 4 };
    enum class ShaderStage : uint32_t { Vertex = 1, Fragment = 2 };

    // Where a buffer lives. GpuOnly is fastest to read for the GPU but can only be filled when created.
    // CpuWritable can be rewritten any time from the CPU (uniforms that change every frame).
    enum class MemoryKind { GpuOnly, CpuWritable };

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

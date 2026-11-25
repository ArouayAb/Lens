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
        Depth32Float, // depth buffer
    };

    enum class BufferUsage : uint32_t { Vertex = 1, Index = 2, Uniform = 4 };
    enum class ShaderStage : uint32_t { Vertex = 1, Fragment = 2 };

    // Where a buffer lives. GpuOnly is fastest to read for the GPU but can only be filled when created.
    // CpuWritable can be rewritten any time from the CPU (uniforms that change every frame).
    enum class MemoryKind { GpuOnly, CpuWritable };

    enum class BindingType { UniformBuffer, SampledTexture };

    // How a texture is read between its pixels (filter) and outside of 0..1 (wrap).
    enum class FilterMode { Nearest, Linear };
    enum class WrapMode { Repeat, ClampToEdge, MirroredRepeat };
    enum class CullMode { None, Back };

    enum class BackendKind { Vulkan, Null };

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

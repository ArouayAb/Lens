#pragma once

#include <lens/core/Immovable.hpp>
#include "util/Log.hpp"
#include "rhi/Types.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace Lens::Rhi {

    // --- Buffers ------------------------------------------------------------------------------------

    struct BufferDesc {
        uint64_t size{0};
        BufferUsage usage{BufferUsage::Vertex};
        MemoryKind memory{MemoryKind::GpuOnly};
    };

    class Buffer : public Immovable {
    public:
        virtual ~Buffer() = default;
        [[nodiscard]] virtual uint64_t size() const noexcept = 0;
        // Only for CpuWritable buffers.
        virtual void write(const void* data, uint64_t size, uint64_t offset = 0) = 0;
    };

    // --- Textures -----------------------------------------------------------------------------------

    // How many images a full mip chain has: the picture, then half the size, then half again, down to 1x1.
    // A 256x256 texture has 9 (256, 128, 64, 32, 16, 8, 4, 2, 1); 100x37 has 7.
    [[nodiscard]] constexpr uint32_t fullMipChain(uint32_t width, uint32_t height) noexcept
    {
        uint32_t largest = width > height ? width : height;
        uint32_t levels = 1;
        while (largest > 1) {
            largest >>= 1;
            ++levels;
        }
        return levels;
    }

    // How a shader reads a texture. Mipmaps and anisotropy are what keep a texture from shimmering when it is
    // far away or seen at a grazing angle.
    struct SamplerDesc {
        FilterMode filter{FilterMode::Linear};    // between pixels (stretching and shrinking)
        FilterMode mipFilter{FilterMode::Linear}; // between mip levels
        WrapMode wrapU{WrapMode::Repeat};
        WrapMode wrapV{WrapMode::Repeat};
        float anisotropy{1.0f};                   // 1 = off; the backend clamps it to what the GPU supports
    };

    struct TextureDesc {
        uint32_t width{0};
        uint32_t height{0};
        Format format{Format::Rgba8Srgb};
        uint32_t mipLevels{0}; // 0 = the full chain, 1 = no mipmaps; at most fullMipChain(width, height)
        SamplerDesc sampler{};
    };

    class Texture : public Immovable {
    public:
        virtual ~Texture() = default;
        [[nodiscard]] virtual Extent extent() const noexcept = 0;
        // How many mip levels the texture really has (a backend may fall back to 1 if it cannot generate them).
        [[nodiscard]] virtual uint32_t mipLevels() const noexcept = 0;
    };

    // --- Bind groups: how shaders reach buffers and textures ---------------------------------------
    // A layout says "binding 0 is a uniform buffer visible to the vertex stage". A bind group is a concrete
    // set of resources for such a layout. Pipelines are built against layouts; draws bind groups.

    struct BindingDesc {
        uint32_t binding{0};
        BindingType type{BindingType::UniformBuffer};
        ShaderStage stages{ShaderStage::Vertex};
    };

    struct BindGroupLayoutDesc {
        std::vector<BindingDesc> bindings;
    };

    class BindGroupLayout : public Immovable {
    public:
        virtual ~BindGroupLayout() = default;
    };

    struct BindGroupEntry {
        uint32_t binding{0};
        const Buffer* buffer{nullptr};   // for UniformBuffer bindings
        const Texture* texture{nullptr}; // for SampledTexture bindings
    };

    class BindGroup : public Immovable {
    public:
        virtual ~BindGroup() = default;
    };

    // --- Pipelines ----------------------------------------------------------------------------------
    // One piece of vertex data: which shader input (`location`) it goes to, its type, and where it sits in the vertex.
    struct VertexAttribute {
        uint32_t location{0};
        VertexFormat format{VertexFormat::Float3};
        uint32_t offset{0};
    };

    // How the vertices in a vertex buffer are laid out: `stride` bytes per vertex, with these attributes in them.
    // An empty layout (no attributes) means the mesh layout of Lens::Vertex (position, normal, uv, tangent).
    struct VertexLayout {
        uint32_t stride{0};
        std::vector<VertexAttribute> attributes;
    };

    // The size in bytes of the C++ struct that is written into a uniform buffer bound at a set and binding. A backend that can read
    // its shaders checks it against the shader's own idea of the block, so a struct that drifts from the shader is caught when the
    // pipeline is made.
    struct UniformBlockSize {
        uint32_t set{0};
        uint32_t binding{0};
        uint32_t size{0};
    };

    struct PipelineDesc {
        // Logical name of the shader program, for example "mesh". Each backend finds its own compiled form
        // (SPIR-V, Metal library, DXIL, ...). A real shader pipeline is a later decision.
        std::string shader;
        Format colorFormat{Format::Undefined};
        Format depthFormat{Format::Undefined};
        bool depthTest{true};
        bool depthWrite{true};        // with a depth test: whether what is drawn also hides what comes after (false for lines and overlays)
        Topology topology{Topology::Triangles};
        CullMode cull{CullMode::Back};
        VertexLayout vertexLayout{};  // empty = the mesh layout
        BlendMode blend{BlendMode::None};
        uint32_t samples{1};          // must equal the sample count of the target it draws into
        std::vector<const BindGroupLayout*> bindGroupLayouts; // index in this list = set index in the shader
        std::vector<UniformBlockSize> uniformBlockSizes;      // optional: what to check the shader's uniform blocks against
        uint32_t pushConstantSize{0};                         // small per-draw data sent with the command
        ShaderStage pushConstantStages{ShaderStage::Vertex};
    };

    class Pipeline : public Immovable {
    public:
        virtual ~Pipeline() = default;
    };

} // Lens::Rhi

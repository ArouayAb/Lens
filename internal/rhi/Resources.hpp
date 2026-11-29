#pragma once

#include <lens/core/Immovable.hpp>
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
        // Copies bytes out. Only for CpuReadable buffers, and only once the GPU has finished the frame whose commands filled it (the frame slot has come round again).
        virtual void read(void* destination, uint64_t size, uint64_t offset = 0) const = 0;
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
        [[nodiscard]] virtual Format format() const noexcept = 0;
    };

    // A texture that was compressed ahead of time: every mip level is given, already in blocks (the GPU cannot make the smaller ones from a compressed picture). `levels` are the sizes in bytes of
    // level 0, 1, ... in `data`, one after the other in that order; each must be levelBytes(format, width >> n, height >> n). `format` must be compressed, and the device must support it
    // (Device::supportsFormat).
    struct CompressedTextureDesc {
        uint32_t width{0};
        uint32_t height{0};
        Format format{Format::Astc4x4Srgb};
        std::vector<uint64_t> levels;
        SamplerDesc sampler{};
    };

    // An image that a pass draws into, which a later pass reads like any texture: the scene drawn in HDR and then tone mapped, shadow maps,
    // post effects. It can also have a depth buffer of its own. The backend moves it between "being drawn into" and "being read" by itself:
    // CommandList::beginRendering(texture) makes it drawable, endRendering() makes it readable, and a bind group that holds it can be bound in
    // any later pass (but not in the pass that draws into it, and not before it was drawn into for the first time).
    // A depth texture (colour format Undefined, one sample) only has depth: draw into it with a pipeline that has no colour format, then read it.
    // The most images, besides the first, that one pass can write (see RenderTextureDesc::extraColorFormats).
    inline constexpr uint32_t maxExtraColorAttachments = 3;

    struct RenderTextureDesc {
        Extent extent{};
        Format colorFormat{Format::Rgba16Float}; // Undefined makes a depth texture: no colour at all, and what shaders read is the depth (a shadow map)
        Format depthFormat{Format::Undefined};   // Depth32Float for a depth buffer, Undefined for none (a depth texture needs one)
        // More images that the same pass writes at the same time (a pass can make the normals and the velocity in one go): up to maxExtraColorAttachments, each Rgba16Float, Rg16Float or Rgba8Unorm.
        // They are written by the pipeline's outputs 1, 2 and 3 (output 0 is `colorFormat`), cleared to zero, and read by a bind group entry with `attachment` 1, 2 or 3. They need a colour image, one sample and
        // no cube.
        std::vector<Format> extraColorFormats;
        // Anti-aliasing of the drawing (1, 2, 4 or 8 samples per pixel; Device::sampleCounts says which). What shaders read is always the averaged
        // image, one sample per pixel. Pipelines that draw into the texture must be made for the same count.
        uint32_t samples{1};
        // A cube texture: six square faces (the sky around a scene), read in a shader with a direction instead of a position. Needs a colour format,
        // one sample, no depth and a square extent. Each face and mip level is drawn into by its own pass (beginRendering(texture, face, mip, ...)),
        // and the texture can be read once all of them were.
        bool cube{false};
        // How many mip levels, each half the size of the one before (1 = no mipmaps). Only for cube textures: an environment keeps one blurrier level
        // for every roughness. At most the full chain of the extent.
        uint32_t mipLevels{1};
        // How it is read: linear and clamped by default, so a full-screen pass does not wrap around the edges.
        SamplerDesc sampler{FilterMode::Linear, FilterMode::Nearest, WrapMode::ClampToEdge, WrapMode::ClampToEdge, 1.0f};
    };

    class RenderTexture : public Texture {
    public:
        [[nodiscard]] Format format() const noexcept final { return colorFormat(); }
        [[nodiscard]] virtual Format colorFormat() const noexcept = 0;
        [[nodiscard]] virtual Format depthFormat() const noexcept = 0;
        [[nodiscard]] virtual uint32_t samples() const noexcept = 0;
        [[nodiscard]] virtual bool isCube() const noexcept = 0;
        // How many images besides the first the texture has (RenderTextureDesc::extraColorFormats).
        [[nodiscard]] virtual uint32_t extraColorCount() const noexcept = 0;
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
        uint32_t attachment{0};          // of a render texture: 0 is its colour image, 1 to 3 are its extra images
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
    // An empty layout (no attributes) means the mesh layout of Lens::Vertex (position, normal, uv, tangent). With `none` the pipeline reads no
    // vertex data at all: the vertex shader makes its positions from the vertex number (a full-screen triangle), and a draw needs no vertex buffer.
    struct VertexLayout {
        uint32_t stride{0};
        std::vector<VertexAttribute> attributes;
        bool none{false};
    };

    // Per-instance data: a second vertex buffer (set with CommandList::setInstanceBuffer) whose values change once for each *instance* of a draw and not for each vertex, so that one draw
    // call can draw the same mesh many times, each time with its own values (a matrix of its own). `stride` bytes per instance, with these attributes in them; the attributes' locations
    // continue after the vertex layout's. No attributes: the pipeline has no per-instance data.
    struct InstanceLayout {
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
        std::vector<Format> extraColorFormats; // the formats of the outputs after the first: must be those of the render texture it draws into
        Format depthFormat{Format::Undefined};
        bool depthTest{true};
        bool depthWrite{true};        // with a depth test: whether what is drawn also hides what comes after (false for lines and overlays)
        Topology topology{Topology::Triangles};
        CullMode cull{CullMode::Back};
        VertexLayout vertexLayout{};  // empty = the mesh layout
        InstanceLayout instanceLayout{}; // empty = no per-instance data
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

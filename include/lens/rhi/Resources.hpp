#pragma once

#include <lens/common/Immovable.hpp>
#include <lens/rhi/Types.hpp>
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

    struct TextureDesc {
        uint32_t width{0};
        uint32_t height{0};
        Format format{Format::Rgba8Srgb};
    };

    class Texture : public Immovable {
    public:
        virtual ~Texture() = default;
        [[nodiscard]] virtual Extent extent() const noexcept = 0;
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
    // Every mesh in Lens uses the vertex format Lens::Vertex, so the pipeline does not describe it.

    struct PipelineDesc {
        // Logical name of the shader program, for example "mesh". Each backend finds its own compiled form
        // (SPIR-V, Metal library, DXIL, ...). A real shader pipeline is a later decision.
        std::string shader;
        Format colorFormat{Format::Undefined};
        Format depthFormat{Format::Undefined};
        bool depthTest{true};
        CullMode cull{CullMode::Back};
        std::vector<const BindGroupLayout*> bindGroupLayouts; // index in this list = set index in the shader
        uint32_t pushConstantSize{0};                         // small per-draw data sent with the command
        ShaderStage pushConstantStages{ShaderStage::Vertex};
    };

    class Pipeline : public Immovable {
    public:
        virtual ~Pipeline() = default;
    };

} // Lens::Rhi

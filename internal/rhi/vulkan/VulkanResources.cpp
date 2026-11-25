#include "rhi/vulkan/VulkanResources.hpp"
#include "util/Log.hpp"

#include <stdexcept>
#include "rhi/vulkan/VulkanRenderTexture.hpp"

namespace Lens::Rhi::Vulkan {

    namespace {

        VkShaderStageFlags toVk(ShaderStage stages)
        {
            LENS_LOG_BEGIN(trace, "toVk", stages);
            VkShaderStageFlags flags = 0;
            if (hasFlag(stages, ShaderStage::Vertex)) flags |= VK_SHADER_STAGE_VERTEX_BIT;
            if (hasFlag(stages, ShaderStage::Fragment)) flags |= VK_SHADER_STAGE_FRAGMENT_BIT;
            { LENS_LOG_END(trace, "toVk", flags); return flags; }
        }

        VkBufferUsageFlags toVk(BufferUsage usage)
        {
            LENS_LOG_BEGIN(trace, "toVk", usage);
            VkBufferUsageFlags flags = 0;
            if (hasFlag(usage, BufferUsage::Vertex)) flags |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
            if (hasFlag(usage, BufferUsage::Index)) flags |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
            if (hasFlag(usage, BufferUsage::Uniform)) flags |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
            { LENS_LOG_END(trace, "toVk", flags); return flags; }
        }

        // Resources must come from the same backend as the object they are given to.
        template<typename Concrete, typename Interface>
        const Concrete& expect(const Interface& object)
        {
            LENS_LOG_BEGIN(debug, "expect");
            const auto* concrete = dynamic_cast<const Concrete*>(&object);
            if (concrete == nullptr) {
                throw std::invalid_argument("A resource from a different graphics backend was passed to the Vulkan backend");
            }
            LENS_RETURN(debug, "expect", *concrete);
        }

    } // namespace

    VkFormat toVk(Rhi::Format format)
    {
        LENS_LOG_BEGIN(trace, "toVk", format);
        switch (format) {
            case Rhi::Format::Rgba8Srgb: { LENS_LOG_END(trace, "toVk", VK_FORMAT_R8G8B8A8_SRGB); return VK_FORMAT_R8G8B8A8_SRGB; }
            case Rhi::Format::Rgba8Unorm: { LENS_LOG_END(trace, "toVk", VK_FORMAT_R8G8B8A8_UNORM); return VK_FORMAT_R8G8B8A8_UNORM; }
            case Rhi::Format::Bgra8Srgb: { LENS_LOG_END(trace, "toVk", VK_FORMAT_B8G8R8A8_SRGB); return VK_FORMAT_B8G8R8A8_SRGB; }
            case Rhi::Format::Rgba16Float: { LENS_LOG_END(trace, "toVk", VK_FORMAT_R16G16B16A16_SFLOAT); return VK_FORMAT_R16G16B16A16_SFLOAT; }
            case Rhi::Format::Depth32Float: { LENS_LOG_END(trace, "toVk", VK_FORMAT_D32_SFLOAT); return VK_FORMAT_D32_SFLOAT; }
            case Rhi::Format::Undefined: break;
        }
        { LENS_LOG_END(trace, "toVk", VK_FORMAT_UNDEFINED); return VK_FORMAT_UNDEFINED; }
    }

    Rhi::Format fromVk(VkFormat format)
    {
        LENS_LOG_BEGIN(trace, "fromVk", format);
        switch (format) {
            case VK_FORMAT_R8G8B8A8_SRGB: { LENS_LOG_END(trace, "fromVk", Rhi::Format::Rgba8Srgb); return Rhi::Format::Rgba8Srgb; }
            case VK_FORMAT_R8G8B8A8_UNORM: { LENS_LOG_END(trace, "fromVk", Rhi::Format::Rgba8Unorm); return Rhi::Format::Rgba8Unorm; }
            case VK_FORMAT_B8G8R8A8_SRGB: { LENS_LOG_END(trace, "fromVk", Rhi::Format::Bgra8Srgb); return Rhi::Format::Bgra8Srgb; }
            case VK_FORMAT_R16G16B16A16_SFLOAT: { LENS_LOG_END(trace, "fromVk", Rhi::Format::Rgba16Float); return Rhi::Format::Rgba16Float; }
            case VK_FORMAT_D32_SFLOAT: { LENS_LOG_END(trace, "fromVk", Rhi::Format::Depth32Float); return Rhi::Format::Depth32Float; }
            default: { LENS_LOG_END(trace, "fromVk", Rhi::Format::Undefined); return Rhi::Format::Undefined; }
        }
    }

    // --- Buffer -----------------------------------------------------------------------------------

    VulkanBuffer::VulkanBuffer(const Allocator& allocator, const Device& device, const BufferDesc& desc, const void* initialData)
    {
        LENS_LOG_BEGIN(debug, "VulkanBuffer::VulkanBuffer", allocator, device, desc, initialData);
        const VkBufferUsageFlags usage = toVk(desc.usage);
        if (desc.memory == MemoryKind::CpuWritable) {
            buffer_ = std::make_unique<Vulkan::Buffer>(allocator, desc.size, usage, BufferMemory::HostWritable);
            if (initialData != nullptr) {
                buffer_->write(initialData, desc.size);
            }
        } else if (initialData != nullptr) {
            buffer_ = Vulkan::Buffer::createDeviceLocal(allocator, device, initialData, desc.size, usage);
        } else {
            buffer_ = std::make_unique<Vulkan::Buffer>(allocator, desc.size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                                       BufferMemory::DeviceLocal);
        }
        LENS_LOG_END(debug, "VulkanBuffer::VulkanBuffer");
    }

    void VulkanBuffer::write(const void* data, uint64_t size, uint64_t offset)
    {
        LENS_LOG_BEGIN(trace, "VulkanBuffer::write", data, size, offset);
        buffer_->write(data, size, offset);
        LENS_LOG_END(trace, "VulkanBuffer::write");
    }

    // --- Texture ----------------------------------------------------------------------------------

    VulkanTexture::VulkanTexture(ResourceRegistry& registry, const Allocator& allocator, const Device& device,
                                 const TextureDesc& desc, const void* pixels) :
        registry_(registry),
        extent_{desc.width, desc.height}
    {
        LENS_LOG_BEGIN(debug, "VulkanTexture::VulkanTexture", registry, allocator, device, desc, pixels);
        ImageData image;
        image.width = desc.width;
        image.height = desc.height;
        const auto* bytes = static_cast<const uint8_t*>(pixels);
        image.pixels.assign(bytes, bytes + static_cast<size_t>(desc.width) * desc.height * 4);
        const uint32_t mipLevels = desc.mipLevels == 0 ? fullMipChain(desc.width, desc.height) : desc.mipLevels;
        if (mipLevels > fullMipChain(desc.width, desc.height)) {
            throw std::invalid_argument("A texture cannot have more mip levels than a full chain");
        }
        texture_ = std::make_unique<Vulkan::Texture>(allocator, device, image, toVk(desc.format), mipLevels, desc.sampler);
        registry_.textures.push_back(this); // last, so a constructor that throws leaves nothing registered
        LENS_LOG_END(debug, "VulkanTexture::VulkanTexture");
    }

    VulkanTexture::~VulkanTexture()
    {
        LENS_LOG_BEGIN(debug, "VulkanTexture::~VulkanTexture");
        std::erase(registry_.textures, this);
        LENS_LOG_END(debug, "VulkanTexture::~VulkanTexture");
    }

    // --- Bind groups ------------------------------------------------------------------------------

    namespace {

        VkFormat toVk(VertexFormat format)
        {
            LENS_LOG_BEGIN(trace, "toVk", format);
            switch (format) {
                case VertexFormat::Float2: { LENS_LOG_END(trace, "toVk", VK_FORMAT_R32G32_SFLOAT); return VK_FORMAT_R32G32_SFLOAT; }
                case VertexFormat::Float3: { LENS_LOG_END(trace, "toVk", VK_FORMAT_R32G32B32_SFLOAT); return VK_FORMAT_R32G32B32_SFLOAT; }
                case VertexFormat::Float4: { LENS_LOG_END(trace, "toVk", VK_FORMAT_R32G32B32A32_SFLOAT); return VK_FORMAT_R32G32B32A32_SFLOAT; }
                case VertexFormat::UByte4Norm: { LENS_LOG_END(trace, "toVk", VK_FORMAT_R8G8B8A8_UNORM); return VK_FORMAT_R8G8B8A8_UNORM; }
            }
            { LENS_LOG_END(trace, "toVk", VK_FORMAT_UNDEFINED); return VK_FORMAT_UNDEFINED; }
        }

        VkDescriptorType toVk(BindingType type)
        {
            LENS_LOG_BEGIN(trace, "toVk", type);
            LENS_RETURN(trace, "toVk", type == BindingType::UniformBuffer ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                                                      : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER);
        }

        std::vector<VkDescriptorSetLayoutBinding> toVk(const std::vector<BindingDesc>& bindings)
        {
            LENS_LOG_BEGIN(trace, "toVk", bindings);
            std::vector<VkDescriptorSetLayoutBinding> result;
            for (const BindingDesc& binding : bindings) {
                result.push_back({binding.binding, toVk(binding.type), 1, toVk(binding.stages), nullptr});
            }
            { LENS_LOG_END(trace, "toVk", result); return result; }
        }

    } // namespace

    VulkanBindGroupLayout::VulkanBindGroupLayout(const Device& device, const BindGroupLayoutDesc& desc) :
        bindings_(desc.bindings),
        layout_(device, toVk(desc.bindings))
    {
        LENS_LOG_BEGIN(debug, "VulkanBindGroupLayout::VulkanBindGroupLayout", device, desc);
        LENS_LOG_END(debug, "VulkanBindGroupLayout::VulkanBindGroupLayout");
    }

    VulkanBindGroup::VulkanBindGroup(ResourceRegistry& registry, const Device& device, const DescriptorPool& pool,
                                     const VulkanBindGroupLayout& layout, std::span<const BindGroupEntry> entries) :
        registry_(registry),
        device_(device),
        set_(pool.allocate(layout.native()))
    {
        LENS_LOG_BEGIN(debug, "VulkanBindGroup::VulkanBindGroup", registry, device, pool, layout, entries);
        for (const BindGroupEntry& entry : entries) {
            // The layout says what kind of resource this binding expects.
            const BindingDesc* binding = nullptr;
            for (const BindingDesc& candidate : layout.bindings()) {
                if (candidate.binding == entry.binding) binding = &candidate;
            }
            if (binding == nullptr) {
                throw std::invalid_argument("Bind group entry for a binding the layout does not have");
            }

            if (binding->type == BindingType::UniformBuffer) {
                if (entry.buffer == nullptr) throw std::invalid_argument("Uniform binding without a buffer");
                writeUniformBuffer(device, set_, entry.binding, expect<VulkanBuffer>(*entry.buffer).native());
            } else {
                if (entry.texture == nullptr) throw std::invalid_argument("Texture binding without a texture");
                if (const auto* renderTexture = dynamic_cast<const VulkanRenderTexture*>(entry.texture)) {
                    // Its sampler never changes (no anisotropy), so the descriptor is written once and never refreshed.
                    writeTexture(device, set_, entry.binding, renderTexture->readImage().view(), renderTexture->sampler());
                    continue;
                }
                const VulkanTexture& texture = expect<VulkanTexture>(*entry.texture);
                writeTexture(device, set_, entry.binding, texture.native());
                textureBindings_.push_back({entry.binding, &texture});
            }
        }
        if (!textureBindings_.empty()) {
            registry_.bindGroups.push_back(this);
        }
        LENS_LOG_END(debug, "VulkanBindGroup::VulkanBindGroup");
    }

    VulkanBindGroup::~VulkanBindGroup()
    {
        LENS_LOG_BEGIN(debug, "VulkanBindGroup::~VulkanBindGroup");
        std::erase(registry_.bindGroups, this);
        LENS_LOG_END(debug, "VulkanBindGroup::~VulkanBindGroup");
    }

    void VulkanBindGroup::refresh()
    {
        LENS_LOG_BEGIN(debug, "VulkanBindGroup::refresh");
        for (const TextureBinding& binding : textureBindings_) {
            writeTexture(device_, set_, binding.binding, binding.texture->native());
        }
        LENS_LOG_END(debug, "VulkanBindGroup::refresh");
    }

    // --- Pipeline ---------------------------------------------------------------------------------

    namespace {

        MeshPipelineInfo toVk(const PipelineDesc& desc)
        {
            LENS_LOG_BEGIN(trace, "toVk", desc);
            MeshPipelineInfo info;
            info.shader = desc.shader;
            info.colorFormat = Vulkan::toVk(desc.colorFormat); // qualified: the local overloads would hide it
            info.depthFormat = Vulkan::toVk(desc.depthFormat);
            info.depthTest = desc.depthTest;
            info.depthWrite = desc.depthWrite;
            info.topology = desc.topology == Topology::Lines ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            info.cullMode = desc.cull == CullMode::Back ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE;
            info.alphaBlend = desc.blend == BlendMode::Alpha;
            info.samples = desc.samples;
            info.vertexStride = desc.vertexLayout.stride;
            info.noVertexInput = desc.vertexLayout.none;
            for (const VertexAttribute& attribute : desc.vertexLayout.attributes) {
                info.vertexAttributes.push_back({attribute.location, 0, toVk(attribute.format), attribute.offset});
            }
            uint32_t setIndex = 0;
            for (const BindGroupLayout* layout : desc.bindGroupLayouts) {
                const VulkanBindGroupLayout& vulkanLayout = expect<VulkanBindGroupLayout>(*layout);
                info.setLayouts.push_back(vulkanLayout.native().handle());
                for (const BindingDesc& binding : vulkanLayout.bindings()) {
                    uint32_t blockSize = 0;
                    for (const UniformBlockSize& block : desc.uniformBlockSizes) {
                        if (block.set == setIndex && block.binding == binding.binding) blockSize = block.size;
                    }
                    info.expectedBindings.push_back({setIndex, binding.binding, binding.type, binding.stages, blockSize});
                }
                ++setIndex;
            }
            info.pushConstantSize = desc.pushConstantSize;
            info.pushConstantStages = toVk(desc.pushConstantStages);
            { LENS_LOG_END(trace, "toVk", info); return info; }
        }

    } // namespace

    VulkanPipeline::VulkanPipeline(const Device& device, const PipelineDesc& desc) :
        pipeline_(device, toVk(desc)),
        pushStages_(toVk(desc.pushConstantStages))
    {
        LENS_LOG_BEGIN(debug, "VulkanPipeline::VulkanPipeline", device, desc);
        LENS_LOG_END(debug, "VulkanPipeline::VulkanPipeline");
    }

} // Lens::Rhi::Vulkan

#include "rhi/vulkan/backend/VulkanResources.hpp"

#include <stdexcept>
#include "rhi/vulkan/backend/VulkanRenderTexture.hpp"
#include "util/files/Pixels.hpp"

namespace Lens::Rhi::Vulkan {

    namespace {

        VkShaderStageFlags toVk(ShaderStage stages)
        {
            VkShaderStageFlags flags = 0;
            if (hasFlag(stages, ShaderStage::Vertex)) flags |= VK_SHADER_STAGE_VERTEX_BIT;
            if (hasFlag(stages, ShaderStage::Fragment)) flags |= VK_SHADER_STAGE_FRAGMENT_BIT;
            return flags;
        }

        VkBufferUsageFlags toVk(BufferUsage usage)
        {
            VkBufferUsageFlags flags = 0;
            if (hasFlag(usage, BufferUsage::Vertex)) flags |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
            if (hasFlag(usage, BufferUsage::Index)) flags |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
            if (hasFlag(usage, BufferUsage::Uniform)) flags |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
            return flags;
        }

        // Resources must come from the same backend as the object they are given to.
        template<typename Concrete, typename Interface>
        const Concrete& expect(const Interface& object)
        {
            const auto* concrete = dynamic_cast<const Concrete*>(&object);
            if (concrete == nullptr) {
                throw std::invalid_argument("A resource from a different graphics backend was passed to the Vulkan backend");
            }
            return *concrete;
        }

    } // namespace

    VkFormat toVk(Rhi::Format format)
    {
        switch (format) {
            case Rhi::Format::Rgba8Srgb: return VK_FORMAT_R8G8B8A8_SRGB;
            case Rhi::Format::Rgba8Unorm: return VK_FORMAT_R8G8B8A8_UNORM;
            case Rhi::Format::Bgra8Srgb: return VK_FORMAT_B8G8R8A8_SRGB;
            case Rhi::Format::Rg16Float: return VK_FORMAT_R16G16_SFLOAT;
            case Rhi::Format::Rgba16Float: return VK_FORMAT_R16G16B16A16_SFLOAT;
            case Rhi::Format::Depth32Float: return VK_FORMAT_D32_SFLOAT;
            case Rhi::Format::Astc4x4Srgb: return VK_FORMAT_ASTC_4x4_SRGB_BLOCK;
            case Rhi::Format::Astc4x4Unorm: return VK_FORMAT_ASTC_4x4_UNORM_BLOCK;
            case Rhi::Format::Astc6x6Srgb: return VK_FORMAT_ASTC_6x6_SRGB_BLOCK;
            case Rhi::Format::Astc6x6Unorm: return VK_FORMAT_ASTC_6x6_UNORM_BLOCK;
            case Rhi::Format::Undefined: break;
        }
        return VK_FORMAT_UNDEFINED;
    }

    Rhi::Format fromVk(VkFormat format)
    {
        switch (format) {
            case VK_FORMAT_R8G8B8A8_SRGB: return Rhi::Format::Rgba8Srgb;
            case VK_FORMAT_R8G8B8A8_UNORM: return Rhi::Format::Rgba8Unorm;
            case VK_FORMAT_B8G8R8A8_SRGB: return Rhi::Format::Bgra8Srgb;
            case VK_FORMAT_R16G16_SFLOAT: return Rhi::Format::Rg16Float;
            case VK_FORMAT_R16G16B16A16_SFLOAT: return Rhi::Format::Rgba16Float;
            case VK_FORMAT_D32_SFLOAT: return Rhi::Format::Depth32Float;
            case VK_FORMAT_ASTC_4x4_SRGB_BLOCK: return Rhi::Format::Astc4x4Srgb;
            case VK_FORMAT_ASTC_4x4_UNORM_BLOCK: return Rhi::Format::Astc4x4Unorm;
            case VK_FORMAT_ASTC_6x6_SRGB_BLOCK: return Rhi::Format::Astc6x6Srgb;
            case VK_FORMAT_ASTC_6x6_UNORM_BLOCK: return Rhi::Format::Astc6x6Unorm;
            default: return Rhi::Format::Undefined;
        }
    }

    // --- Buffer -----------------------------------------------------------------------------------

    VulkanBuffer::VulkanBuffer(const Allocator& allocator, const Device& device, const BufferDesc& desc, const void* initialData)
    {
        const VkBufferUsageFlags usage = toVk(desc.usage);
        if (desc.memory == MemoryKind::CpuReadable) {
            readable_ = true;
            buffer_ = std::make_unique<Vulkan::Buffer>(allocator, desc.size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::HostReadable);
        } else if (desc.memory == MemoryKind::CpuWritable) {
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
    }

    void VulkanBuffer::write(const void* data, uint64_t size, uint64_t offset)
    {
        buffer_->write(data, size, offset);
    }

    void VulkanBuffer::read(void* destination, uint64_t size, uint64_t offset) const
    {
        if (!readable_) throw std::logic_error("read() needs a CpuReadable buffer");
        buffer_->read(destination, size, offset);
    }

    // --- Texture ----------------------------------------------------------------------------------

    VulkanTexture::VulkanTexture(ResourceRegistry& registry, const Allocator& allocator, const Device& device,
                                 const TextureDesc& desc, const void* pixels) :
        registry_(registry),
        extent_{desc.width, desc.height}
    {
        ImageData image;
        image.width = desc.width;
        image.height = desc.height;
        const auto* bytes = static_cast<const uint8_t*>(pixels);
        image.pixels.assign(bytes, bytes + Internal::rgbaByteCount(desc.width, desc.height));
        const uint32_t mipLevels = desc.mipLevels == 0 ? fullMipChain(desc.width, desc.height) : desc.mipLevels;
        if (mipLevels > fullMipChain(desc.width, desc.height)) {
            throw std::invalid_argument("A texture cannot have more mip levels than a full chain");
        }
        format_ = desc.format;
        texture_ = std::make_unique<Vulkan::Texture>(allocator, device, image, toVk(desc.format), mipLevels, desc.sampler);
        registry_.textures.push_back(this); // last, so a constructor that throws leaves nothing registered
    }

    VulkanTexture::VulkanTexture(ResourceRegistry& registry, const Allocator& allocator, const Device& device, const CompressedTextureDesc& desc, const void* data) :
        registry_(registry),
        extent_{desc.width, desc.height},
        format_(desc.format)
    {
        if (!isCompressed(desc.format)) throw std::invalid_argument("A compressed texture needs a compressed format");
        if (desc.width == 0 || desc.height == 0) throw std::invalid_argument("A compressed texture needs a size");
        if (desc.levels.empty() || desc.levels.size() > fullMipChain(desc.width, desc.height)) throw std::invalid_argument("A compressed texture needs from one mip level to a full chain");
        uint32_t width = desc.width;
        uint32_t height = desc.height;
        uint64_t total = 0;
        for (const uint64_t size : desc.levels) {
            if (size != levelBytes(desc.format, width, height)) throw std::invalid_argument("A compressed level has not the size its format needs");
            total += size;
            width = width > 1 ? width / 2 : 1;
            height = height > 1 ? height / 2 : 1;
        }
        texture_ = std::make_unique<Vulkan::Texture>(allocator, device, std::span<const uint8_t>(static_cast<const uint8_t*>(data), static_cast<size_t>(total)), toVk(desc.format),
                                                     VkExtent2D{desc.width, desc.height}, desc.levels, desc.sampler);
        registry_.textures.push_back(this);
    }

    VulkanTexture::~VulkanTexture()
    {
        std::erase(registry_.textures, this);
    }

    // --- Bind groups ------------------------------------------------------------------------------

    namespace {

        VkFormat toVk(VertexFormat format)
        {
            switch (format) {
                case VertexFormat::Float2: return VK_FORMAT_R32G32_SFLOAT;
                case VertexFormat::Float3: return VK_FORMAT_R32G32B32_SFLOAT;
                case VertexFormat::Float4: return VK_FORMAT_R32G32B32A32_SFLOAT;
                case VertexFormat::UByte4Norm: return VK_FORMAT_R8G8B8A8_UNORM;
            }
            return VK_FORMAT_UNDEFINED;
        }

        VkDescriptorType toVk(BindingType type)
        {
            return type == BindingType::UniformBuffer ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                                                      : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        }

        std::vector<VkDescriptorSetLayoutBinding> toVk(const std::vector<BindingDesc>& bindings)
        {
            std::vector<VkDescriptorSetLayoutBinding> result;
            for (const BindingDesc& binding : bindings) {
                result.push_back({binding.binding, toVk(binding.type), 1, toVk(binding.stages), nullptr});
            }
            return result;
        }

    } // namespace

    VulkanBindGroupLayout::VulkanBindGroupLayout(const Device& device, const BindGroupLayoutDesc& desc) :
        bindings_(desc.bindings),
        layout_(device, toVk(desc.bindings))
    {
    }

    VulkanBindGroup::VulkanBindGroup(ResourceRegistry& registry, const Device& device, DescriptorPool& pool,
                                     const VulkanBindGroupLayout& layout, std::span<const BindGroupEntry> entries) :
        registry_(registry),
        device_(device),
        pool_(pool),
        allocation_(pool.allocate(layout.native()))
    {
        try {
            write(layout, entries);
        } catch (...) {
            pool_.free(allocation_); // the destructor does not run for a constructor that throws
            throw;
        }
        if (!textureBindings_.empty()) {
            registry_.bindGroups.push_back(this);
        }
    }

    void VulkanBindGroup::write(const VulkanBindGroupLayout& layout, std::span<const BindGroupEntry> entries)
    {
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
                writeUniformBuffer(device_, allocation_.set, entry.binding, expect<VulkanBuffer>(*entry.buffer).native());
            } else {
                if (entry.texture == nullptr) throw std::invalid_argument("Texture binding without a texture");
                if (const auto* renderTexture = dynamic_cast<const VulkanRenderTexture*>(entry.texture)) {
                    if (entry.attachment > renderTexture->extraColorCount()) throw std::invalid_argument("A bind group entry names an attachment that the render texture does not have");
                    const Image& image = entry.attachment == 0 ? renderTexture->readImage() : renderTexture->extraColor(entry.attachment - 1);
                    // Its sampler never changes (no anisotropy), so the descriptor is written once and never refreshed.
                    writeTexture(device_, allocation_.set, entry.binding, image.view(), renderTexture->sampler());
                    continue;
                }
                if (entry.attachment != 0) throw std::invalid_argument("Only a render texture has attachments");
                const VulkanTexture& texture = expect<VulkanTexture>(*entry.texture);
                writeTexture(device_, allocation_.set, entry.binding, texture.native());
                textureBindings_.push_back({entry.binding, &texture});
            }
        }
    }

    VulkanBindGroup::~VulkanBindGroup()
    {
        std::erase(registry_.bindGroups, this);
        pool_.free(allocation_);
    }

    void VulkanBindGroup::refresh()
    {
        for (const TextureBinding& binding : textureBindings_) {
            writeTexture(device_, allocation_.set, binding.binding, binding.texture->native());
        }
    }

    // --- Pipeline ---------------------------------------------------------------------------------

    namespace {

        MeshPipelineInfo toVk(const PipelineDesc& desc)
        {
            MeshPipelineInfo info;
            info.shader = desc.shader;
            info.colorFormat = Vulkan::toVk(desc.colorFormat); // qualified: the local overloads would hide it
            for (const Format extra : desc.extraColorFormats) info.extraColorFormats.push_back(Vulkan::toVk(extra));
            info.depthFormat = Vulkan::toVk(desc.depthFormat);
            info.depthTest = desc.depthTest;
            info.depthWrite = desc.depthWrite;
            info.topology = desc.topology == Topology::Lines ? VK_PRIMITIVE_TOPOLOGY_LINE_LIST : VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            info.cullMode = desc.cull == CullMode::Back ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE;
            info.alphaBlend = desc.blend == BlendMode::Alpha;
            info.additiveBlend = desc.blend == BlendMode::Additive;
            info.samples = desc.samples;
            info.vertexStride = desc.vertexLayout.stride;
            info.noVertexInput = desc.vertexLayout.none;
            for (const VertexAttribute& attribute : desc.vertexLayout.attributes) {
                info.vertexAttributes.push_back({attribute.location, 0, toVk(attribute.format), attribute.offset});
            }
            info.instanceStride = desc.instanceLayout.stride;
            for (const VertexAttribute& attribute : desc.instanceLayout.attributes) {
                info.instanceAttributes.push_back({attribute.location, 1, toVk(attribute.format), attribute.offset});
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
            return info;
        }

    } // namespace

    VulkanPipeline::VulkanPipeline(const Device& device, const PipelineDesc& desc) :
        pipeline_(device, toVk(desc)),
        pushStages_(toVk(desc.pushConstantStages))
    {
    }

} // Lens::Rhi::Vulkan

#pragma once

#include "rhi/Resources.hpp"
#include "rhi/vulkan/memory/Allocator.hpp"
#include "rhi/vulkan/memory/Buffer.hpp"
#include "rhi/vulkan/pipeline/Descriptors.hpp"
#include "rhi/vulkan/core/Device.hpp"
#include "rhi/vulkan/pipeline/MeshPipeline.hpp"
#include "rhi/vulkan/memory/Texture.hpp"
#include <memory>
#include <span>
#include <vector>

// The classes below implement the API-neutral resources with the Vulkan wrappers of this backend.
// Inside them, always write Vulkan::Buffer / Vulkan::Texture for the wrappers: a bare `Buffer` would name
// the interface class they inherit from.

namespace Lens::Rhi::Vulkan {

    [[nodiscard]] VkFormat toVk(Rhi::Format format);
    [[nodiscard]] Rhi::Format fromVk(VkFormat format);

    class VulkanBuffer final : public Rhi::Buffer {
    public:
        VulkanBuffer(const Allocator& allocator, const Device& device, const BufferDesc& desc, const void* initialData);

        [[nodiscard]] uint64_t size() const noexcept override { return buffer_->size(); }
        void write(const void* data, uint64_t size, uint64_t offset = 0) override;
        void read(void* destination, uint64_t size, uint64_t offset = 0) const override;
        [[nodiscard]] bool isReadable() const noexcept { return readable_; }

        [[nodiscard]] const Vulkan::Buffer& native() const noexcept { return *buffer_; }

    private:
        std::unique_ptr<Vulkan::Buffer> buffer_;
        bool readable_{false};
    };

    class VulkanTexture;
    class VulkanBindGroup;

    // Remembers which textures and bind groups exist, so that when the anisotropy ceiling changes the samplers can be
    // rebuilt and the descriptors that use them rewritten. Owned by the device; resources register themselves.
    struct ResourceRegistry {
        std::vector<VulkanTexture*> textures;
        std::vector<VulkanBindGroup*> bindGroups;
    };

    class VulkanTexture final : public Rhi::Texture {
    public:
        VulkanTexture(ResourceRegistry& registry, const Allocator& allocator, const Device& device, const TextureDesc& desc,
                      const void* pixels);
        VulkanTexture(ResourceRegistry& registry, const Allocator& allocator, const Device& device, const CompressedTextureDesc& desc, const void* data);
        ~VulkanTexture() override;

        [[nodiscard]] Rhi::Extent extent() const noexcept override { return extent_; }
        [[nodiscard]] uint32_t mipLevels() const noexcept override { return texture_->mipLevels(); }
        [[nodiscard]] Rhi::Format format() const noexcept override { return format_; }
        [[nodiscard]] const Vulkan::Texture& native() const noexcept { return *texture_; }
        [[nodiscard]] Vulkan::Texture& nativeMutable() noexcept { return *texture_; }

    private:
        ResourceRegistry& registry_;
        Rhi::Extent extent_;
        Rhi::Format format_{Rhi::Format::Rgba8Srgb};
        std::unique_ptr<Vulkan::Texture> texture_;
    };

    class VulkanBindGroupLayout final : public Rhi::BindGroupLayout {
    public:
        VulkanBindGroupLayout(const Device& device, const BindGroupLayoutDesc& desc);

        [[nodiscard]] const DescriptorSetLayout& native() const noexcept { return layout_; }
        [[nodiscard]] const std::vector<BindingDesc>& bindings() const noexcept { return bindings_; }

    private:
        std::vector<BindingDesc> bindings_;
        DescriptorSetLayout layout_;
    };

    class VulkanBindGroup final : public Rhi::BindGroup {
    public:
        VulkanBindGroup(ResourceRegistry& registry, const Device& device, DescriptorPool& pool,
                        const VulkanBindGroupLayout& layout, std::span<const BindGroupEntry> entries);
        ~VulkanBindGroup() override;

        [[nodiscard]] VkDescriptorSet native() const noexcept { return allocation_.set; }

        // Writes the texture descriptors again (their samplers were rebuilt). The GPU must be idle.
        void refresh();

    private:
        void write(const VulkanBindGroupLayout& layout, std::span<const BindGroupEntry> entries); // the descriptors of the entries

        struct TextureBinding {
            uint32_t binding;
            const VulkanTexture* texture;
        };

        ResourceRegistry& registry_;
        const Device& device_;
        DescriptorPool& pool_;
        DescriptorSetAllocation allocation_; // given back to the pool when the bind group goes
        std::vector<TextureBinding> textureBindings_;
    };

    class VulkanPipeline final : public Rhi::Pipeline {
    public:
        VulkanPipeline(const Device& device, const PipelineDesc& desc);

        [[nodiscard]] VkPipeline native() const noexcept { return pipeline_.handle(); }
        [[nodiscard]] VkPipelineLayout layout() const noexcept { return pipeline_.layout(); }
        [[nodiscard]] VkShaderStageFlags pushStages() const noexcept { return pushStages_; }

    private:
        MeshPipeline pipeline_;
        VkShaderStageFlags pushStages_;
    };

} // Lens::Rhi::Vulkan

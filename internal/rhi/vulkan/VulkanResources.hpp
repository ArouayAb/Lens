#pragma once

#include "rhi/Resources.hpp"
#include "rhi/vulkan/Allocator.hpp"
#include "rhi/vulkan/Buffer.hpp"
#include "rhi/vulkan/Descriptors.hpp"
#include "rhi/vulkan/Device.hpp"
#include "rhi/vulkan/MeshPipeline.hpp"
#include "rhi/vulkan/Texture.hpp"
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

        [[nodiscard]] const Vulkan::Buffer& native() const noexcept { return *buffer_; }

    private:
        std::unique_ptr<Vulkan::Buffer> buffer_;
    };

    class VulkanTexture final : public Rhi::Texture {
    public:
        VulkanTexture(const Allocator& allocator, const Device& device, const TextureDesc& desc, const void* pixels);

        [[nodiscard]] Rhi::Extent extent() const noexcept override { return extent_; }
        [[nodiscard]] uint32_t mipLevels() const noexcept override { return texture_->mipLevels(); }
        [[nodiscard]] const Vulkan::Texture& native() const noexcept { return *texture_; }

    private:
        Rhi::Extent extent_;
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
        VulkanBindGroup(const Device& device, const DescriptorPool& pool, const VulkanBindGroupLayout& layout,
                        std::span<const BindGroupEntry> entries);

        [[nodiscard]] VkDescriptorSet native() const noexcept { return set_; }

    private:
        VkDescriptorSet set_{VK_NULL_HANDLE}; // owned by the descriptor pool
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

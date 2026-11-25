#pragma once

#include <vulkan/vulkan_core.h>
#include "util/Log.hpp"
#include <lens/core/Immovable.hpp>
#include "rhi/vulkan/Buffer.hpp"
#include "rhi/vulkan/Device.hpp"
#include "rhi/vulkan/Texture.hpp"
#include <span>

namespace Lens::Rhi::Vulkan {

    // Describes which resources a shader expects in one "descriptor set" (binding 0: a uniform buffer, ...).
    class DescriptorSetLayout : Immovable {
    public:
        DescriptorSetLayout(const Device& device, std::span<const VkDescriptorSetLayoutBinding> bindings);
        ~DescriptorSetLayout();

        [[nodiscard]] VkDescriptorSetLayout handle() const noexcept { return layout_; }

    private:
        VkDevice device_;
        VkDescriptorSetLayout layout_{VK_NULL_HANDLE};
    };

    // Memory that descriptor sets are allocated from.
    class DescriptorPool : Immovable {
    public:
        DescriptorPool(const Device& device, uint32_t maxSets, std::span<const VkDescriptorPoolSize> sizes);
        ~DescriptorPool();

        // A descriptor set is the actual bundle of resources a draw call uses. Freed together with the pool.
        [[nodiscard]] VkDescriptorSet allocate(const DescriptorSetLayout& layout) const;

    private:
        VkDevice device_;
        VkDescriptorPool pool_{VK_NULL_HANDLE};
    };

    void writeUniformBuffer(const Device& device, VkDescriptorSet set, uint32_t binding, const Buffer& buffer);
    void writeTexture(const Device& device, VkDescriptorSet set, uint32_t binding, const Texture& texture);
    // The same for any image that is read in the shader-read layout, with its sampler (a render texture, for example).
    void writeTexture(const Device& device, VkDescriptorSet set, uint32_t binding, VkImageView view, VkSampler sampler);

} // Lens::Rhi::Vulkan

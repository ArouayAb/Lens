#pragma once

#include <vulkan/vulkan_core.h>
#include <lens/core/Immovable.hpp>
#include "rhi/vulkan/memory/Buffer.hpp"
#include "rhi/vulkan/core/Device.hpp"
#include "rhi/vulkan/memory/Texture.hpp"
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

    // A descriptor set and the pool it came from (a set is given back to that pool).
    struct DescriptorSetAllocation {
        VkDescriptorSet set{VK_NULL_HANDLE};
        VkDescriptorPool pool{VK_NULL_HANDLE};
    };

    // Memory that descriptor sets are allocated from. It is a list of pools: when the last one is full a new one is made, so the number of bind groups has no limit of its own (each pool holds
    // `setsPerPool` sets). A set that is given back can be allocated again.
    class DescriptorPool : Immovable {
    public:
        // `setsPerPool` sets in each pool, with room in it for `uniformBuffersPerSet` and `texturesPerSet` descriptors in every one of them.
        DescriptorPool(const Device& device, uint32_t setsPerPool, uint32_t uniformBuffersPerSet, uint32_t texturesPerSet);
        ~DescriptorPool();

        // A descriptor set is the actual bundle of resources a draw call uses. Freed with `free`, or with the pool.
        [[nodiscard]] DescriptorSetAllocation allocate(const DescriptorSetLayout& layout);
        // Gives a set back. The GPU must not use it any more.
        void free(const DescriptorSetAllocation& allocation) noexcept;

        // How many pools there are now (1 until the first fills up).
        [[nodiscard]] size_t poolCount() const noexcept { return pools_.size(); }

    private:
        VkDescriptorPool makePool();

        VkDevice device_;
        uint32_t setsPerPool_;
        uint32_t uniformBuffersPerSet_;
        uint32_t texturesPerSet_;
        std::vector<VkDescriptorPool> pools_;
    };

    void writeUniformBuffer(const Device& device, VkDescriptorSet set, uint32_t binding, const Buffer& buffer);
    void writeTexture(const Device& device, VkDescriptorSet set, uint32_t binding, const Texture& texture);
    // The same for any image that is read in the shader-read layout, with its sampler (a render texture, for example).
    void writeTexture(const Device& device, VkDescriptorSet set, uint32_t binding, VkImageView view, VkSampler sampler);

} // Lens::Rhi::Vulkan

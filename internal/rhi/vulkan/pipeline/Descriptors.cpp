#include "rhi/vulkan/pipeline/Descriptors.hpp"

namespace Lens::Rhi::Vulkan {

    DescriptorSetLayout::DescriptorSetLayout(const Device& device, std::span<const VkDescriptorSetLayoutBinding> bindings) :
        device_(device.handle())
    {
        VkDescriptorSetLayoutCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        createInfo.bindingCount = static_cast<uint32_t>(bindings.size());
        createInfo.pBindings = bindings.data();
        LENS_VK_CHECK(vkCreateDescriptorSetLayout(device_, &createInfo, nullptr, &layout_));
    }

    DescriptorSetLayout::~DescriptorSetLayout()
    {
        vkDestroyDescriptorSetLayout(device_, layout_, nullptr);
    }

    DescriptorPool::DescriptorPool(const Device& device, uint32_t setsPerPool, uint32_t uniformBuffersPerSet, uint32_t texturesPerSet) :
        device_(device.handle()),
        setsPerPool_(setsPerPool),
        uniformBuffersPerSet_(uniformBuffersPerSet),
        texturesPerSet_(texturesPerSet)
    {
        pools_.push_back(makePool());
    }

    DescriptorPool::~DescriptorPool()
    {
        for (const VkDescriptorPool pool : pools_) vkDestroyDescriptorPool(device_, pool, nullptr);
    }

    VkDescriptorPool DescriptorPool::makePool()
    {
        const VkDescriptorPoolSize sizes[] = {
            {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, setsPerPool_ * uniformBuffersPerSet_},
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, setsPerPool_ * texturesPerSet_},
        };
        VkDescriptorPoolCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        createInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT; // a bind group gives its set back when it goes
        createInfo.maxSets = setsPerPool_;
        createInfo.poolSizeCount = 2;
        createInfo.pPoolSizes = sizes;
        VkDescriptorPool pool = VK_NULL_HANDLE;
        LENS_VK_CHECK(vkCreateDescriptorPool(device_, &createInfo, nullptr, &pool));
        return pool;
    }

    DescriptorSetAllocation DescriptorPool::allocate(const DescriptorSetLayout& layout)
    {
        const VkDescriptorSetLayout layouts[] = {layout.handle()};
        VkDescriptorSetAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocInfo.descriptorSetCount = 1;
        allocInfo.pSetLayouts = layouts;

        // The newest pool first (older ones only have the room that freed sets left, and are tried after it), then every other, then a new one.
        for (size_t i = pools_.size(); i-- > 0;) {
            allocInfo.descriptorPool = pools_[i];
            VkDescriptorSet set = VK_NULL_HANDLE;
            const VkResult result = vkAllocateDescriptorSets(device_, &allocInfo, &set);
            if (result == VK_SUCCESS) return {set, pools_[i]};
            if (result != VK_ERROR_OUT_OF_POOL_MEMORY && result != VK_ERROR_FRAGMENTED_POOL) LENS_VK_CHECK(result);
        }
        pools_.push_back(makePool());
        allocInfo.descriptorPool = pools_.back();
        VkDescriptorSet set = VK_NULL_HANDLE;
        LENS_VK_CHECK(vkAllocateDescriptorSets(device_, &allocInfo, &set));
        return {set, pools_.back()};
    }

    void DescriptorPool::free(const DescriptorSetAllocation& allocation) noexcept
    {
        if (allocation.set == VK_NULL_HANDLE) return;
        vkFreeDescriptorSets(device_, allocation.pool, 1, &allocation.set);
    }

    void writeUniformBuffer(const Device& device, VkDescriptorSet set, uint32_t binding, const Buffer& buffer)
    {
        VkDescriptorBufferInfo bufferInfo{};
        bufferInfo.buffer = buffer.handle();
        bufferInfo.range = buffer.size();

        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = set;
        write.dstBinding = binding;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        write.pBufferInfo = &bufferInfo;
        vkUpdateDescriptorSets(device.handle(), 1, &write, 0, nullptr);
    }

    void writeTexture(const Device& device, VkDescriptorSet set, uint32_t binding, const Texture& texture)
    {
        writeTexture(device, set, binding, texture.view(), texture.sampler());
    }

    void writeTexture(const Device& device, VkDescriptorSet set, uint32_t binding, VkImageView view, VkSampler sampler)
    {
        VkDescriptorImageInfo imageInfo{};
        imageInfo.sampler = sampler;
        imageInfo.imageView = view;
        imageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        VkWriteDescriptorSet write{};
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = set;
        write.dstBinding = binding;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.pImageInfo = &imageInfo;
        vkUpdateDescriptorSets(device.handle(), 1, &write, 0, nullptr);
    }

} // Lens::Rhi::Vulkan

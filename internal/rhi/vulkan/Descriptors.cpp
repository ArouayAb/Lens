#include "rhi/vulkan/Descriptors.hpp"
#include "util/Log.hpp"

namespace Lens::Rhi::Vulkan {

    DescriptorSetLayout::DescriptorSetLayout(const Device& device, std::span<const VkDescriptorSetLayoutBinding> bindings) :
        device_(device.handle())
    {
        LENS_LOG_BEGIN(debug, "DescriptorSetLayout::DescriptorSetLayout", device, bindings);
        VkDescriptorSetLayoutCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        createInfo.bindingCount = static_cast<uint32_t>(bindings.size());
        createInfo.pBindings = bindings.data();
        LENS_VK_CHECK(vkCreateDescriptorSetLayout(device_, &createInfo, nullptr, &layout_));
        LENS_LOG_END(debug, "DescriptorSetLayout::DescriptorSetLayout");
    }

    DescriptorSetLayout::~DescriptorSetLayout()
    {
        LENS_LOG_BEGIN(debug, "DescriptorSetLayout::~DescriptorSetLayout");
        vkDestroyDescriptorSetLayout(device_, layout_, nullptr);
        LENS_LOG_END(debug, "DescriptorSetLayout::~DescriptorSetLayout");
    }

    DescriptorPool::DescriptorPool(const Device& device, uint32_t maxSets, std::span<const VkDescriptorPoolSize> sizes) :
        device_(device.handle())
    {
        LENS_LOG_BEGIN(debug, "DescriptorPool::DescriptorPool", device, maxSets, sizes);
        VkDescriptorPoolCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        createInfo.maxSets = maxSets;
        createInfo.poolSizeCount = static_cast<uint32_t>(sizes.size());
        createInfo.pPoolSizes = sizes.data();
        LENS_VK_CHECK(vkCreateDescriptorPool(device_, &createInfo, nullptr, &pool_));
        LENS_LOG_END(debug, "DescriptorPool::DescriptorPool");
    }

    DescriptorPool::~DescriptorPool()
    {
        LENS_LOG_BEGIN(debug, "DescriptorPool::~DescriptorPool");
        vkDestroyDescriptorPool(device_, pool_, nullptr);
        LENS_LOG_END(debug, "DescriptorPool::~DescriptorPool");
    }

    VkDescriptorSet DescriptorPool::allocate(const DescriptorSetLayout& layout) const
    {
        LENS_LOG_BEGIN(debug, "DescriptorPool::allocate", layout);
        const VkDescriptorSetLayout layouts[] = {layout.handle()};
        VkDescriptorSetAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        allocInfo.descriptorPool = pool_;
        allocInfo.descriptorSetCount = 1;
        allocInfo.pSetLayouts = layouts;

        VkDescriptorSet set = VK_NULL_HANDLE;
        LENS_VK_CHECK(vkAllocateDescriptorSets(device_, &allocInfo, &set));
        { LENS_LOG_END(debug, "DescriptorPool::allocate", set); return set; }
    }

    void writeUniformBuffer(const Device& device, VkDescriptorSet set, uint32_t binding, const Buffer& buffer)
    {
        LENS_LOG_BEGIN(debug, "writeUniformBuffer", device, set, binding, buffer);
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
        LENS_LOG_END(debug, "writeUniformBuffer");
    }

    void writeTexture(const Device& device, VkDescriptorSet set, uint32_t binding, const Texture& texture)
    {
        LENS_LOG_BEGIN(debug, "writeTexture", device, set, binding, texture);
        writeTexture(device, set, binding, texture.view(), texture.sampler());
        LENS_LOG_END(debug, "writeTexture");
    }

    void writeTexture(const Device& device, VkDescriptorSet set, uint32_t binding, VkImageView view, VkSampler sampler)
    {
        LENS_LOG_BEGIN(debug, "writeTexture", device, set, binding, view, sampler);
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
        LENS_LOG_END(debug, "writeTexture");
    }

} // Lens::Rhi::Vulkan

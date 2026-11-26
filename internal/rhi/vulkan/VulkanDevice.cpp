#define VMA_STATIC_VULKAN_FUNCTIONS 1
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 0
#include <vk_mem_alloc.h>
#include "util/Log.hpp"

#include "rhi/vulkan/VulkanDevice.hpp"

#include <array>
#include <stdexcept>
#include "rhi/vulkan/VulkanOffscreenTarget.hpp"
#include "rhi/vulkan/VulkanRenderTexture.hpp"
#include "rhi/vulkan/VulkanResources.hpp"
#include "rhi/vulkan/VulkanWindowTarget.hpp"

namespace Lens::Rhi::Vulkan {

    namespace {

        template<typename Concrete, typename Interface>
        const Concrete& expect(const Interface& object)
        {
            const auto* concrete = dynamic_cast<const Concrete*>(&object);
            if (concrete == nullptr) {
                throw std::invalid_argument("A resource from a different graphics backend was passed to the Vulkan backend");
            }
            return *concrete;
        }

        std::unique_ptr<Surface> makeSurface(const Rhi::DeviceDesc& desc, const Instance& instance)
        {
            return desc.window != nullptr ? std::make_unique<Surface>(desc.window->handle, instance) : nullptr;
        }

        DescriptorPool makePool(const Vulkan::Device& device)
        {
            const std::array<VkDescriptorPoolSize, 2> sizes{{
                {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 128},
                {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 128},
            }};
            return DescriptorPool(device, 256, sizes);
        }

    } // namespace

    VulkanDevice::VulkanDevice(const Rhi::DeviceDesc& desc) :
        windowHandle_(desc.window != nullptr ? desc.window->handle : nullptr),
        instance_(desc.window != nullptr),
        surface_(makeSurface(desc, instance_)),
        device_(instance_, surface_ ? surface_->handle() : VK_NULL_HANDLE),
        descriptorPool_(makePool(device_))
    {
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(device_.physical(), &properties);
        name_ = properties.deviceName;
        LENS_LOG(info, "Vulkan device \"{}\": Vulkan {}.{}.{}, validation {}", name_, VK_API_VERSION_MAJOR(properties.apiVersion),
                 VK_API_VERSION_MINOR(properties.apiVersion), VK_API_VERSION_PATCH(properties.apiVersion), desc.validation ? "on" : "off");
    }

    VulkanDevice::~VulkanDevice() = default;

    std::unique_ptr<Rhi::Buffer> VulkanDevice::createBuffer(const BufferDesc& desc, const void* initialData)
    {
        return std::make_unique<VulkanBuffer>(allocator_, device_, desc, initialData);
    }

    std::unique_ptr<Rhi::Texture> VulkanDevice::createTexture(const TextureDesc& desc, const void* pixels)
    {
        return std::make_unique<VulkanTexture>(registry_, allocator_, device_, desc, pixels);
    }

    std::unique_ptr<Rhi::RenderTexture> VulkanDevice::createRenderTexture(const RenderTextureDesc& desc)
    {
        return std::make_unique<VulkanRenderTexture>(allocator_, device_, desc);
    }

    void VulkanDevice::setAnisotropyCeiling(float ceiling)
    {
        if (ceiling < 1.0f) {
            throw std::invalid_argument("The anisotropy ceiling is at least 1 (1 means off)");
        }
        if (ceiling == device_.anisotropyCeiling()) {
            return;
        }
        // Samplers and the descriptors that point to them cannot change while the GPU may be using them.
        device_.waitIdle();
        device_.setAnisotropyCeiling(ceiling);
        for (VulkanTexture* texture : registry_.textures) {
            texture->nativeMutable().rebuildSampler(device_);
        }
        for (VulkanBindGroup* group : registry_.bindGroups) {
            group->refresh();
        }
    }

    Rhi::MemoryUsage VulkanDevice::memoryUsage() const
    {
        VkPhysicalDeviceMemoryProperties properties;
        vkGetPhysicalDeviceMemoryProperties(device_.physical(), &properties);
        std::array<VmaBudget, VK_MAX_MEMORY_HEAPS> budgets{};
        vmaGetHeapBudgets(allocator_.handle(), budgets.data());

        // Only the heaps that live on the GPU (all of the memory on a machine with unified memory, like Apple silicon).
        Rhi::MemoryUsage usage;
        for (uint32_t heap = 0; heap < properties.memoryHeapCount; ++heap) {
            if ((properties.memoryHeaps[heap].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) != 0) {
                usage.used += budgets[heap].statistics.allocationBytes;
                usage.budget += budgets[heap].budget;
            }
        }
        return usage;
    }

    std::unique_ptr<Rhi::BindGroupLayout> VulkanDevice::createBindGroupLayout(const BindGroupLayoutDesc& desc)
    {
        return std::make_unique<VulkanBindGroupLayout>(device_, desc);
    }

    std::unique_ptr<Rhi::BindGroup> VulkanDevice::createBindGroup(
            const Rhi::BindGroupLayout& layout, std::span<const BindGroupEntry> entries)
    {
        return std::make_unique<VulkanBindGroup>(registry_, device_, descriptorPool_, expect<VulkanBindGroupLayout>(layout), entries);
    }

    std::unique_ptr<Rhi::Pipeline> VulkanDevice::createPipeline(const PipelineDesc& desc)
    {
        return std::make_unique<VulkanPipeline>(device_, desc);
    }

    std::unique_ptr<Rhi::RenderTarget> VulkanDevice::createWindowTarget(const Rhi::NativeWindow& window)
    {
        if (!surface_ || window.handle != windowHandle_) {
            throw std::logic_error("A Vulkan window target must use the window the device was created with");
        }
        return std::make_unique<VulkanWindowTarget>(*surface_, device_, allocator_, window);
    }

    std::unique_ptr<OffscreenTarget> VulkanDevice::createOffscreenTarget(Extent extent)
    {
        return std::make_unique<VulkanOffscreenTarget>(device_, allocator_, extent);
    }

    void VulkanDevice::waitIdle()
    {
        device_.waitIdle();
    }

    std::unique_ptr<Rhi::Device> createVulkanDevice(const Rhi::DeviceDesc& desc)
    {
        return std::make_unique<VulkanDevice>(desc);
    }

} // Lens::Rhi::Vulkan

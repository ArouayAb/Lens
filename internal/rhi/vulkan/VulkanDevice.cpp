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
            LENS_LOG_BEGIN(debug, "expect");
            const auto* concrete = dynamic_cast<const Concrete*>(&object);
            if (concrete == nullptr) {
                throw std::invalid_argument("A resource from a different graphics backend was passed to the Vulkan backend");
            }
            LENS_RETURN(debug, "expect", *concrete);
        }

        std::unique_ptr<Surface> makeSurface(const Rhi::DeviceDesc& desc, const Instance& instance)
        {
            LENS_LOG_BEGIN(debug, "makeSurface", desc, instance);
            LENS_RETURN(debug, "makeSurface", desc.window != nullptr ? std::make_unique<Surface>(desc.window->handle, instance) : nullptr);
        }

        DescriptorPool makePool(const Vulkan::Device& device)
        {
            LENS_LOG_BEGIN(debug, "makePool", device);
            const std::array<VkDescriptorPoolSize, 2> sizes{{
                {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 128},
                {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 128},
            }};
            { LENS_LOG_END(debug, "makePool"); return DescriptorPool(device, 256, sizes); }
        }

    } // namespace

    VulkanDevice::VulkanDevice(const Rhi::DeviceDesc& desc) :
        windowHandle_(desc.window != nullptr ? desc.window->handle : nullptr),
        instance_(desc.window != nullptr),
        surface_(makeSurface(desc, instance_)),
        device_(instance_, surface_ ? surface_->handle() : VK_NULL_HANDLE),
        descriptorPool_(makePool(device_))
    {
        LENS_LOG_BEGIN(info, "VulkanDevice::VulkanDevice", desc);
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(device_.physical(), &properties);
        name_ = properties.deviceName;
        LENS_LOG_END(info, "VulkanDevice::VulkanDevice");
    }

    VulkanDevice::~VulkanDevice() = default;

    std::unique_ptr<Rhi::Buffer> VulkanDevice::createBuffer(const BufferDesc& desc, const void* initialData)
    {
        LENS_LOG_BEGIN(debug, "VulkanDevice::createBuffer", desc, initialData);
        LENS_RETURN(debug, "VulkanDevice::createBuffer", std::make_unique<VulkanBuffer>(allocator_, device_, desc, initialData));
    }

    std::unique_ptr<Rhi::Texture> VulkanDevice::createTexture(const TextureDesc& desc, const void* pixels)
    {
        LENS_LOG_BEGIN(debug, "VulkanDevice::createTexture", desc, pixels);
        LENS_RETURN(debug, "VulkanDevice::createTexture", std::make_unique<VulkanTexture>(registry_, allocator_, device_, desc, pixels));
    }

    std::unique_ptr<Rhi::RenderTexture> VulkanDevice::createRenderTexture(const RenderTextureDesc& desc)
    {
        LENS_LOG_BEGIN(debug, "VulkanDevice::createRenderTexture", desc);
        LENS_RETURN(debug, "VulkanDevice::createRenderTexture", std::make_unique<VulkanRenderTexture>(allocator_, device_, desc));
    }

    void VulkanDevice::setAnisotropyCeiling(float ceiling)
    {
        LENS_LOG_BEGIN(debug, "VulkanDevice::setAnisotropyCeiling", ceiling);
        if (ceiling < 1.0f) {
            throw std::invalid_argument("The anisotropy ceiling is at least 1 (1 means off)");
        }
        if (ceiling == device_.anisotropyCeiling()) {
            LENS_RETURN_VOID(debug, "VulkanDevice::setAnisotropyCeiling");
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
        LENS_LOG_END(debug, "VulkanDevice::setAnisotropyCeiling");
    }

    Rhi::MemoryUsage VulkanDevice::memoryUsage() const
    {
        LENS_LOG_BEGIN(debug, "VulkanDevice::memoryUsage");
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
        { LENS_LOG_END(debug, "VulkanDevice::memoryUsage", usage); return usage; }
    }

    std::unique_ptr<Rhi::BindGroupLayout> VulkanDevice::createBindGroupLayout(const BindGroupLayoutDesc& desc)
    {
        LENS_LOG_BEGIN(debug, "VulkanDevice::createBindGroupLayout", desc);
        LENS_RETURN(debug, "VulkanDevice::createBindGroupLayout", std::make_unique<VulkanBindGroupLayout>(device_, desc));
    }

    std::unique_ptr<Rhi::BindGroup> VulkanDevice::createBindGroup(
            const Rhi::BindGroupLayout& layout, std::span<const BindGroupEntry> entries)
    {
        LENS_LOG_BEGIN(debug, "VulkanDevice::createBindGroup", layout, entries);
        LENS_RETURN(debug, "VulkanDevice::createBindGroup", std::make_unique<VulkanBindGroup>(registry_, device_, descriptorPool_, expect<VulkanBindGroupLayout>(layout), entries));
    }

    std::unique_ptr<Rhi::Pipeline> VulkanDevice::createPipeline(const PipelineDesc& desc)
    {
        LENS_LOG_BEGIN(debug, "VulkanDevice::createPipeline", desc);
        LENS_RETURN(debug, "VulkanDevice::createPipeline", std::make_unique<VulkanPipeline>(device_, desc));
    }

    std::unique_ptr<Rhi::RenderTarget> VulkanDevice::createWindowTarget(const Rhi::NativeWindow& window)
    {
        LENS_LOG_BEGIN(debug, "VulkanDevice::createWindowTarget", window);
        if (!surface_ || window.handle != windowHandle_) {
            throw std::logic_error("A Vulkan window target must use the window the device was created with");
        }
        LENS_RETURN(debug, "VulkanDevice::createWindowTarget", std::make_unique<VulkanWindowTarget>(*surface_, device_, allocator_, window));
    }

    std::unique_ptr<OffscreenTarget> VulkanDevice::createOffscreenTarget(Extent extent)
    {
        LENS_LOG_BEGIN(debug, "VulkanDevice::createOffscreenTarget", extent);
        LENS_RETURN(debug, "VulkanDevice::createOffscreenTarget", std::make_unique<VulkanOffscreenTarget>(device_, allocator_, extent));
    }

    void VulkanDevice::waitIdle()
    {
        LENS_LOG_BEGIN(debug, "VulkanDevice::waitIdle");
        device_.waitIdle();
        LENS_LOG_END(debug, "VulkanDevice::waitIdle");
    }

    std::unique_ptr<Rhi::Device> createVulkanDevice(const Rhi::DeviceDesc& desc)
    {
        LENS_LOG_BEGIN(info, "createVulkanDevice", desc);
        LENS_RETURN(info, "createVulkanDevice", std::make_unique<VulkanDevice>(desc));
    }

} // Lens::Rhi::Vulkan

#include <lens/rhi/vulkan/VulkanDevice.hpp>

#include <array>
#include <stdexcept>
#include <lens/rhi/vulkan/VulkanOffscreenTarget.hpp>
#include <lens/rhi/vulkan/VulkanResources.hpp>
#include <lens/rhi/vulkan/VulkanWindowTarget.hpp>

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
    }

    VulkanDevice::~VulkanDevice() = default;

    std::unique_ptr<Rhi::Buffer> VulkanDevice::createBuffer(const BufferDesc& desc, const void* initialData)
    {
        return std::make_unique<VulkanBuffer>(allocator_, device_, desc, initialData);
    }

    std::unique_ptr<Rhi::Texture> VulkanDevice::createTexture(const TextureDesc& desc, const void* pixels)
    {
        return std::make_unique<VulkanTexture>(allocator_, device_, desc, pixels);
    }

    std::unique_ptr<Rhi::BindGroupLayout> VulkanDevice::createBindGroupLayout(const BindGroupLayoutDesc& desc)
    {
        return std::make_unique<VulkanBindGroupLayout>(device_, desc);
    }

    std::unique_ptr<Rhi::BindGroup> VulkanDevice::createBindGroup(
            const Rhi::BindGroupLayout& layout, std::span<const BindGroupEntry> entries)
    {
        return std::make_unique<VulkanBindGroup>(device_, descriptorPool_, expect<VulkanBindGroupLayout>(layout), entries);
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

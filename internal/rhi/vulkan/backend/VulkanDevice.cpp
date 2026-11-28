#define VMA_STATIC_VULKAN_FUNCTIONS 1
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 0
#include <vk_mem_alloc.h>
#include "util/diagnostics/Log.hpp"

#include "rhi/vulkan/backend/VulkanDevice.hpp"

#include <array>
#include <stdexcept>
#include "rhi/vulkan/commands/Barriers.hpp"
#include "rhi/vulkan/memory/Buffer.hpp"
#include "rhi/vulkan/backend/VulkanOffscreenTarget.hpp"
#include "rhi/vulkan/backend/VulkanRenderTexture.hpp"
#include "rhi/vulkan/backend/VulkanResources.hpp"
#include "rhi/vulkan/backend/VulkanWindowTarget.hpp"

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
            // A pool of 1024 sets, with room for the biggest bind group the engine has (a material: one uniform buffer and five textures); a scene with more makes more pools.
            return DescriptorPool(device, 1024, 2, 6);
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

    std::unique_ptr<Rhi::Texture> VulkanDevice::createCompressedTexture(const CompressedTextureDesc& desc, const void* data)
    {
        if (data == nullptr) throw std::invalid_argument("createCompressedTexture needs data");
        if (!supportsFormat(desc.format)) throw std::invalid_argument("This device cannot sample that compressed format");
        return std::make_unique<VulkanTexture>(registry_, allocator_, device_, desc, data);
    }

    bool VulkanDevice::supportsFormat(Format format) const
    {
        const VkFormat vk = toVk(format);
        return vk != VK_FORMAT_UNDEFINED && device_.canSample(vk);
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

    std::vector<uint8_t> VulkanDevice::readRenderTexture(const Rhi::RenderTexture& texture, uint32_t attachment)
    {
        const VulkanRenderTexture& source = expect<VulkanRenderTexture>(texture);
        if (source.isCube() || source.color() == nullptr) throw std::invalid_argument("Only the colour images of a flat render texture can be read back");
        if (attachment > source.extraColorCount()) throw std::invalid_argument("The render texture does not have that attachment");
        const Image& image = attachment == 0 ? *source.color() : source.extraColor(attachment - 1);
        const Format format = attachment == 0 ? source.colorFormat() : source.extraColorFormat(attachment - 1);
        device_.waitIdle();
        const Extent extent = source.extent();
        const VkDeviceSize byteCount = static_cast<VkDeviceSize>(extent.width) * extent.height * bytesPerPixel(format);
        Buffer destination(allocator_, byteCount, VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::HostReadable);
        // The image is in the layout shaders read it in (its pass has ended): it goes to the one that is copied from, and back.
        device_.immediateSubmit([&](VkCommandBuffer commandBuffer) {
            const VkPipelineStageFlags2 all = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
            const VkAccessFlags2 anyAccess = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
            transitionImage(commandBuffer, {image.handle(), VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, all, anyAccess, VK_PIPELINE_STAGE_2_COPY_BIT,
                                            VK_ACCESS_2_TRANSFER_READ_BIT});
            VkBufferImageCopy region{};
            region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            region.imageSubresource.layerCount = 1;
            region.imageExtent = {extent.width, extent.height, 1};
            vkCmdCopyImageToBuffer(commandBuffer, image.handle(), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, destination.handle(), 1, &region);
            transitionImage(commandBuffer, {image.handle(), VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT,
                                            VK_ACCESS_2_TRANSFER_READ_BIT, all, anyAccess});
        });
        std::vector<uint8_t> pixels(static_cast<size_t>(byteCount));
        destination.read(pixels.data(), byteCount);
        return pixels;
    }

    std::unique_ptr<Rhi::Device> createVulkanDevice(const Rhi::DeviceDesc& desc)
    {
        return std::make_unique<VulkanDevice>(desc);
    }

} // Lens::Rhi::Vulkan

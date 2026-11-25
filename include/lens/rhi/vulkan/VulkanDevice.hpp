#pragma once

#include <lens/rhi/Device.hpp>
#include <lens/rhi/vulkan/Allocator.hpp>
#include <lens/rhi/vulkan/Debug.hpp>
#include <lens/rhi/vulkan/Descriptors.hpp>
#include <lens/rhi/vulkan/Device.hpp>
#include <lens/rhi/vulkan/Instance.hpp>
#include <lens/rhi/vulkan/Surface.hpp>
#include <memory>
#include <string>

namespace Lens::Rhi::Vulkan {

    // The Vulkan implementation of Rhi::Device. Owns the instance, the GPU, the memory allocator and the
    // descriptor pool. Everything created from it must be destroyed before it.
    class VulkanDevice final : public Rhi::Device {
    public:
        explicit VulkanDevice(const Rhi::DeviceDesc& desc);
        ~VulkanDevice() override;

        [[nodiscard]] std::string name() const override { return name_; }

        [[nodiscard]] std::unique_ptr<Rhi::Buffer> createBuffer(const BufferDesc& desc, const void* initialData) override;
        [[nodiscard]] std::unique_ptr<Rhi::Texture> createTexture(const TextureDesc& desc, const void* pixels) override;
        [[nodiscard]] std::unique_ptr<Rhi::BindGroupLayout> createBindGroupLayout(const BindGroupLayoutDesc& desc) override;
        [[nodiscard]] std::unique_ptr<Rhi::BindGroup> createBindGroup(
                const Rhi::BindGroupLayout& layout, std::span<const BindGroupEntry> entries) override;
        [[nodiscard]] std::unique_ptr<Rhi::Pipeline> createPipeline(const PipelineDesc& desc) override;
        [[nodiscard]] std::unique_ptr<Rhi::RenderTarget> createWindowTarget(const Rhi::NativeWindow& window) override;
        [[nodiscard]] std::unique_ptr<OffscreenTarget> createOffscreenTarget(Extent extent) override;

        void waitIdle() override;

    private:
        void* windowHandle_;
        Instance instance_;
        Debug debug_{instance_};
        std::unique_ptr<Surface> surface_; // only when a window was given
        Vulkan::Device device_;
        Allocator allocator_{instance_, device_};
        DescriptorPool descriptorPool_;
        std::string name_;
    };

    [[nodiscard]] std::unique_ptr<Rhi::Device> createVulkanDevice(const Rhi::DeviceDesc& desc);

} // Lens::Rhi::Vulkan

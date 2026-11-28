#pragma once

#include "rhi/Device.hpp"
#include "rhi/vulkan/memory/Allocator.hpp"
#include "rhi/vulkan/core/Debug.hpp"
#include "rhi/vulkan/pipeline/Descriptors.hpp"
#include "rhi/vulkan/core/Device.hpp"
#include "rhi/vulkan/core/Instance.hpp"
#include "rhi/vulkan/swapchain/Surface.hpp"
#include "rhi/vulkan/backend/VulkanResources.hpp"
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
        [[nodiscard]] std::unique_ptr<Rhi::Texture> createCompressedTexture(const CompressedTextureDesc& desc, const void* data) override;
        [[nodiscard]] bool supportsFormat(Format format) const override;
        [[nodiscard]] std::unique_ptr<Rhi::RenderTexture> createRenderTexture(const RenderTextureDesc& desc) override;
        [[nodiscard]] std::unique_ptr<Rhi::BindGroupLayout> createBindGroupLayout(const BindGroupLayoutDesc& desc) override;
        [[nodiscard]] std::unique_ptr<Rhi::BindGroup> createBindGroup(
                const Rhi::BindGroupLayout& layout, std::span<const BindGroupEntry> entries) override;
        [[nodiscard]] std::unique_ptr<Rhi::Pipeline> createPipeline(const PipelineDesc& desc) override;
        [[nodiscard]] std::unique_ptr<Rhi::RenderTarget> createWindowTarget(const Rhi::NativeWindow& window) override;
        [[nodiscard]] std::unique_ptr<OffscreenTarget> createOffscreenTarget(Extent extent) override;
        [[nodiscard]] uint32_t sampleCounts() const override { return device_.sampleCounts(); }

        [[nodiscard]] float maxAnisotropy() const override { return device_.maxSamplerAnisotropy(); }
        void setAnisotropyCeiling(float ceiling) override;
        [[nodiscard]] Rhi::MemoryUsage memoryUsage() const override;

        void waitIdle() override;
        [[nodiscard]] std::vector<uint8_t> readRenderTexture(const Rhi::RenderTexture& texture, uint32_t attachment) override;

    private:
        void* windowHandle_;
        Instance instance_;
        Debug debug_{instance_};
        std::unique_ptr<Surface> surface_; // only when a window was given
        Vulkan::Device device_;
        Allocator allocator_{instance_, device_};
        DescriptorPool descriptorPool_;
        ResourceRegistry registry_; // textures and bind groups that exist (resources are destroyed before the device)
        std::string name_;
    };

    [[nodiscard]] std::unique_ptr<Rhi::Device> createVulkanDevice(const Rhi::DeviceDesc& desc);

} // Lens::Rhi::Vulkan

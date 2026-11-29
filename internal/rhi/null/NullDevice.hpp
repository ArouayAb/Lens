#pragma once

#include "rhi/Device.hpp"
#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace Lens::Rhi::Null {

    // What the null backend saw. Tests read this to check what the engine asked for.
    struct NullStats {
        size_t buffers{0};
        size_t textures{0};
        size_t textureMipLevels{0}; // mip levels of all textures together (a texture without mipmaps counts 1)
        size_t renderTextures{0};   // render textures created
        size_t renderTexturePasses{0}; // passes that drew into a render texture (they are also counted in renderPasses)
        size_t bindGroupLayouts{0};
        size_t bindGroups{0};
        size_t pipelines{0};
        size_t blendedPipelines{0};    // pipelines that mix with what is already on screen
        size_t additivePipelines{0};   // those of them that add to it
        Format lastRenderTextureFormat{Format::Undefined}; // the colour format of the render texture the last texture pass drew into
        uint32_t lastRenderTextureSamples{0}; // the sample count of the render texture the last texture pass drew into (0: none yet)
        size_t targets{0};
        size_t bytesInUse{0};          // buffers and textures that exist right now
        float anisotropyCeiling{16.0f};
        size_t anisotropyChanges{0};   // times setAnisotropyCeiling was called

        size_t frames{0};          // completed beginFrame / endFrame pairs
        size_t renderPasses{0};    // beginRendering calls
        size_t pipelineBinds{0};
        size_t bindGroupBinds{0};
        size_t pushConstantBytes{0};
        size_t regions{0};         // beginRegion calls
        size_t copiesToBuffer{0};  // copyToBuffer calls
        size_t waitIdles{0};       // times the CPU was asked to wait for the whole GPU
        size_t viewports{0};       // setViewport calls
        size_t draws{0};           // drawIndexed calls
        size_t indices{0};         // total indices drawn (the indices of the mesh, times its instances)
        size_t instances{0};       // total instances drawn: a draw call draws one or many
        size_t unindexedDraws{0};  // draw calls without an index buffer (lines)
        size_t vertices{0};        // total vertices drawn by those
        std::array<float, 4> lastClearColor{0.0f, 0.0f, 0.0f, 1.0f};
    };

    // A backend that does no GPU work. It checks that the interface is used correctly (for example that
    // drawing only happens between beginRendering and endRendering) and counts what happens.
    // Use it for tests, and as the reference that proves the engine does not depend on a graphics API.
    class NullDevice final : public Rhi::Device {
    public:
        NullDevice() = default;

        [[nodiscard]] std::string name() const override { return "Null device"; }
        [[nodiscard]] const NullStats& stats() const noexcept { return stats_; }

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
        // The null backend supports every count, so tests can exercise them all.
        [[nodiscard]] uint32_t sampleCounts() const override { return 1u | 2u | 4u | 8u; }

        [[nodiscard]] float maxAnisotropy() const override { return 16.0f; }
        void setAnisotropyCeiling(float ceiling) override;
        [[nodiscard]] Rhi::MemoryUsage memoryUsage() const override { return {stats_.bytesInUse, 0}; }

        void waitIdle() override { ++stats_.waitIdles; }
        [[nodiscard]] std::vector<uint8_t> readRenderTexture(const RenderTexture& texture, uint32_t attachment) override;

    private:
        NullStats stats_;
    };

    [[nodiscard]] std::unique_ptr<Rhi::Device> createNullDevice(const Rhi::DeviceDesc& desc);

} // Lens::Rhi::Null

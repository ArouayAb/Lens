#include "engine/post/ThumbnailPass.hpp"

#include <stdexcept>

namespace Lens::Internal {

    ThumbnailPass::ThumbnailPass(Rhi::Device& device, const Rhi::BindGroupLayout& sourceLayout, uint32_t slots) : pending_(slots)
    {
        Rhi::RenderTextureDesc image;
        image.extent = {thumbnailColumns, thumbnailRows};
        image.colorFormat = Rhi::Format::Rgba8Unorm; // the shader encodes sRGB itself
        image_ = device.createRenderTexture(image);

        Rhi::PipelineDesc pipeline;
        pipeline.shader = "thumbnail";
        pipeline.colorFormat = Rhi::Format::Rgba8Unorm;
        pipeline.depthTest = false;
        pipeline.depthWrite = false;
        pipeline.cull = Rhi::CullMode::None;
        pipeline.vertexLayout.none = true;
        pipeline.bindGroupLayouts = {&sourceLayout};
        pipeline.pushConstantSize = sizeof(Push);
        pipeline.pushConstantStages = Rhi::ShaderStage::Fragment;
        pipeline_ = device.createPipeline(pipeline);

        for (uint32_t slot = 0; slot < slots; ++slot) buffers_.push_back(device.createBuffer({thumbnailBytes, Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuReadable}, nullptr));
    }

    void ThumbnailPass::record(Rhi::CommandList& commandList, const Rhi::BindGroup& source, float exposureStops, ToneMapper mapper, uint32_t slot, uint64_t frame)
    {
        if (slot >= buffers_.size()) throw std::out_of_range("ThumbnailPass::record: no such frame slot");
        const Push push{exposureFactor(exposureStops), static_cast<uint32_t>(mapper), {1.0f / thumbnailColumns, 1.0f / thumbnailRows}};
        commandList.beginRegion("Thumbnail");
        commandList.beginRendering(*image_, {});
        commandList.setPipeline(*pipeline_);
        commandList.setBindGroup(0, source);
        commandList.pushConstants(&push, sizeof(push));
        commandList.draw(3);
        commandList.endRendering();
        commandList.copyToBuffer(*image_, *buffers_[slot]);
        commandList.endRegion();
        pending_[slot] = frame;
    }

    std::optional<uint64_t> ThumbnailPass::collect(uint32_t slot, std::span<uint8_t> pixels)
    {
        if (slot >= buffers_.size() || pixels.size() != thumbnailBytes || !pending_[slot]) return std::nullopt;
        buffers_[slot]->read(pixels.data(), thumbnailBytes);
        const std::optional<uint64_t> frame = pending_[slot];
        pending_[slot].reset();
        return frame;
    }

} // Lens::Internal

#include "engine/OverlayRenderer.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include <array>

namespace Lens::Internal {

    OverlayRenderer::OverlayRenderer(Rhi::Device& device, const Rhi::RenderTarget& target) : device_(device)
    {
        LENS_LOG_BEGIN(debug, "OverlayRenderer::OverlayRenderer", device, target);
        // The font texture itself comes later (see font()): its size depends on the size of the picture.
        layout_ = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});

        // Position and texture coordinates as two floats each, then the colour as four bytes: 20 bytes per vertex.
        Rhi::PipelineDesc pipeline;
        pipeline.shader = "overlay";
        pipeline.colorFormat = target.colorFormat();
        pipeline.depthFormat = target.depthFormat(); // the render pass has a depth image; the overlay just does not use it
        pipeline.depthTest = false;
        pipeline.cull = Rhi::CullMode::None;
        pipeline.blend = Rhi::BlendMode::Alpha;
        pipeline.vertexLayout.stride = sizeof(OverlayVertex);
        pipeline.vertexLayout.attributes = {
            {0, Rhi::VertexFormat::Float2, static_cast<uint32_t>(offsetof(OverlayVertex, x))},
            {1, Rhi::VertexFormat::Float2, static_cast<uint32_t>(offsetof(OverlayVertex, u))},
            {2, Rhi::VertexFormat::UByte4Norm, static_cast<uint32_t>(offsetof(OverlayVertex, r))},
        };
        pipeline.bindGroupLayouts = {layout_.get()};
        pipeline.pushConstantSize = sizeof(float) * 2; // the size of the picture in pixels
        pipeline.pushConstantStages = Rhi::ShaderStage::Vertex;
        pipeline.samples = 1; // it draws into the target itself, after the scene was anti-aliased and brought there
        pipeline_ = device.createPipeline(pipeline);

        std::vector<uint32_t> indices;
        indices.reserve(static_cast<size_t>(maxQuads) * 6);
        for (uint32_t quad = 0; quad < maxQuads; ++quad) {
            const uint32_t base = quad * 4;
            for (const uint32_t offset : {0u, 1u, 2u, 0u, 2u, 3u}) indices.push_back(base + offset);
        }
        indices_ = device.createBuffer({indices.size() * sizeof(uint32_t), Rhi::BufferUsage::Index, Rhi::MemoryKind::GpuOnly}, indices.data());

        for (uint32_t frame = 0; frame < target.framesInFlight(); ++frame) {
            vertices_.push_back(device.createBuffer(
                    {static_cast<uint64_t>(maxQuads) * 4 * sizeof(OverlayVertex), Rhi::BufferUsage::Vertex, Rhi::MemoryKind::CpuWritable}));
        }
        LENS_LOG_END(debug, "OverlayRenderer::OverlayRenderer");
    }

    const OverlayFont& OverlayRenderer::font(int height)
    {
        LENS_LOG_BEGIN(debug, "OverlayRenderer::font", height);
        if (font_ && font_->pixelHeight() == height) {
            LENS_RETURN(debug, "OverlayRenderer::font", *font_);
        }

        // A new size: the old atlas may still be in use by frames in flight, so wait before replacing it.
        if (font_) {
            device_.waitIdle();
            atlasGroup_.reset();
            atlas_.reset();
        }
        font_ = std::make_unique<OverlayFont>(height);

        // The letters are drawn one atlas pixel to one screen pixel, so a nearest filter keeps them exactly as baked.
        const ImageData& atlas = font_->atlas();
        Rhi::TextureDesc desc{atlas.width, atlas.height, Rhi::Format::Rgba8Srgb, 1, {}};
        desc.sampler.filter = Rhi::FilterMode::Nearest;
        desc.sampler.mipFilter = Rhi::FilterMode::Nearest;
        desc.sampler.wrapU = Rhi::WrapMode::ClampToEdge;
        desc.sampler.wrapV = Rhi::WrapMode::ClampToEdge;
        desc.sampler.anisotropy = 1.0f;
        atlas_ = device_.createTexture(desc, atlas.pixels.data());
        const Rhi::BindGroupEntry entry{0, nullptr, atlas_.get()};
        atlasGroup_ = device_.createBindGroup(*layout_, {&entry, 1});
        LENS_RETURN(debug, "OverlayRenderer::font", *font_);
    }

    uint32_t OverlayRenderer::draw(Rhi::CommandList& commandList, uint32_t frame, Rhi::Extent screen, const OverlayBuilder& overlay)
    {
        LENS_LOG_BEGIN(trace, "OverlayRenderer::draw", commandList, frame, screen, overlay);
        const uint32_t quads = std::min(static_cast<uint32_t>(overlay.quadCount()), maxQuads);
        if (quads == 0 || frame >= vertices_.size() || !atlasGroup_) { // no font yet: nothing to draw with
            { LENS_LOG_END(trace, "OverlayRenderer::draw", 0); return 0; }
        }

        vertices_[frame]->write(overlay.vertices().data(), static_cast<uint64_t>(quads) * 4 * sizeof(OverlayVertex));

        const std::array<float, 2> size{static_cast<float>(screen.width), static_cast<float>(screen.height)};
        commandList.setPipeline(*pipeline_);
        commandList.setBindGroup(0, *atlasGroup_);
        commandList.pushConstants(size.data(), sizeof(size));
        commandList.setVertexBuffer(*vertices_[frame]);
        commandList.setIndexBuffer(*indices_);
        commandList.drawIndexed(quads * 6);
        { LENS_LOG_END(trace, "OverlayRenderer::draw", quads); return quads; }
    }

} // Lens::Internal

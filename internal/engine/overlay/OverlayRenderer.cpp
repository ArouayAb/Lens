#include "engine/overlay/OverlayRenderer.hpp"

#include <algorithm>
#include <array>

namespace Lens::Internal {

    OverlayRenderer::OverlayRenderer(Rhi::Device& device, const Rhi::RenderTarget& target) : device_(device)
    {
        // The font texture itself comes later (see prepare()): it depends on which fonts and sizes the frame uses.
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
    }

    void OverlayRenderer::prepare(const std::vector<const OverlayFont*>& fonts)
    {
        const auto has = [&](uint64_t id) {
            return std::any_of(members_.begin(), members_.end(), [&](const Member& member) { return member.id == id; });
        };
        std::vector<Member> added;
        for (const OverlayFont* font : fonts) {
            if (has(font->id()) || std::any_of(added.begin(), added.end(), [&](const Member& member) { return member.id == font->id(); })) continue;
            added.push_back({font->id(), font->atlas(), 0.0f});
        }
        if (added.empty() && atlasGroup_) return; // everything is in already

        // The new fonts first, then what the atlas had, as long as it fits.
        std::vector<Member> all = std::move(added);
        for (Member& old : members_) all.push_back(std::move(old));
        rebuild(std::move(all));
    }

    void OverlayRenderer::rebuild(std::vector<Member> members)
    {
        // Frames in flight may still read the old atlas: wait before replacing it.
        device_.waitIdle();
        atlasGroup_.reset();
        atlas_.reset();

        uint32_t width = 1;
        uint32_t height = 0;
        std::vector<Member> kept;
        for (Member& member : members) {
            if (height + member.picture.height > maxAtlasHeight) continue; // does not fit: this font is not drawn
            member.y = static_cast<float>(height);
            height += member.picture.height;
            width = std::max(width, member.picture.width);
            kept.push_back(std::move(member));
        }
        members_ = std::move(kept);
        if (members_.empty()) {
            atlasWidth_ = atlasHeight_ = 1.0f;
            return;
        }

        ImageData combined{width, height, std::vector<uint8_t>(static_cast<size_t>(width) * height * 4, 0)};
        for (const Member& member : members_) {
            for (uint32_t row = 0; row < member.picture.height; ++row) {
                const uint8_t* from = member.picture.pixels.data() + static_cast<size_t>(row) * member.picture.width * 4;
                uint8_t* to = combined.pixels.data() + (static_cast<size_t>(member.y) + row) * width * 4;
                std::copy(from, from + static_cast<size_t>(member.picture.width) * 4, to);
            }
        }
        atlasWidth_ = static_cast<float>(width);
        atlasHeight_ = static_cast<float>(height);

        // The letters are drawn one atlas pixel to one screen pixel, so a nearest filter keeps them exactly as baked.
        Rhi::TextureDesc desc{width, height, Rhi::Format::Rgba8Srgb, 1, {}};
        desc.sampler.filter = Rhi::FilterMode::Nearest;
        desc.sampler.mipFilter = Rhi::FilterMode::Nearest;
        desc.sampler.wrapU = Rhi::WrapMode::ClampToEdge;
        desc.sampler.wrapV = Rhi::WrapMode::ClampToEdge;
        desc.sampler.anisotropy = 1.0f;
        atlas_ = device_.createTexture(desc, combined.pixels.data());
        const Rhi::BindGroupEntry entry{0, nullptr, atlas_.get()};
        atlasGroup_ = device_.createBindGroup(*layout_, {&entry, 1});
        ++atlasBuilds_;
    }

    GlyphSheet OverlayRenderer::sheet(const OverlayFont& font) const
    {
        for (const Member& member : members_) {
            if (member.id == font.id()) return GlyphSheet(font, 0.0f, member.y, atlasWidth_, atlasHeight_);
        }
        return {};
    }

    uint32_t OverlayRenderer::draw(Rhi::CommandList& commandList, uint32_t frame, Rhi::Extent screen, const OverlayBuilder& overlay)
    {
        const uint32_t quads = std::min(static_cast<uint32_t>(overlay.quadCount()), maxQuads);
        if (quads == 0 || frame >= vertices_.size() || !atlasGroup_) { // no font yet: nothing to draw with
            return 0;
        }

        vertices_[frame]->write(overlay.vertices().data(), static_cast<uint64_t>(quads) * 4 * sizeof(OverlayVertex));

        const std::array<float, 2> size{static_cast<float>(screen.width), static_cast<float>(screen.height)};
        commandList.setPipeline(*pipeline_);
        commandList.setBindGroup(0, *atlasGroup_);
        commandList.pushConstants(size.data(), sizeof(size));
        commandList.setVertexBuffer(*vertices_[frame]);
        commandList.setIndexBuffer(*indices_);
        commandList.drawIndexed(quads * 6);
        return quads;
    }

} // Lens::Internal

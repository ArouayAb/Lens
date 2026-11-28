#include "engine/post/BloomPass.hpp"

#include <algorithm>
#include <bit>
#include <stdexcept>

namespace Lens::Internal {

    namespace {

        // The least size of the smallest level: below this a level is a few pixels and adds nothing.
        constexpr uint32_t smallestSide = 8;
        constexpr uint32_t mostLevels = 6;

        // How far the tent of each step on the way up reaches, in pixels of the smaller image.
        constexpr float tentRadius = 1.0f;

        Rhi::Extent half(Rhi::Extent extent)
        {
            return {std::max(extent.width / 2, 1u), std::max(extent.height / 2, 1u)};
        }

    } // namespace

    BloomPass::BloomPass(Rhi::Device& device) : device_(device)
    {
        oneLayout_ = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
        twoLayout_ = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, {1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});

        Rhi::PipelineDesc desc;
        desc.colorFormat = Rhi::Format::Rgba16Float;
        desc.depthFormat = Rhi::Format::Undefined;
        desc.depthTest = false;
        desc.depthWrite = false;
        desc.cull = Rhi::CullMode::None;
        desc.vertexLayout.none = true; // the vertex shader makes the triangle from the vertex number
        desc.pushConstantStages = Rhi::ShaderStage::Fragment;

        desc.shader = "bloomdown";
        desc.bindGroupLayouts = {oneLayout_.get()};
        desc.pushConstantSize = sizeof(DownPush);
        downPipeline_ = device.createPipeline(desc);

        desc.shader = "bloomup";
        desc.bindGroupLayouts = {twoLayout_.get()};
        desc.pushConstantSize = sizeof(UpPush);
        upPipeline_ = device.createPipeline(desc);
    }

    uint32_t BloomPass::levelsFor(Rhi::Extent source)
    {
        // Each level is half the size of the one before and the first is half the source: stop when the smaller side would go below `smallestSide`.
        const uint32_t side = std::min(source.width, source.height) / 2; // the first level's smaller side
        if (side == 0) return 0;
        const uint32_t levels = static_cast<uint32_t>(std::bit_width(side)) - static_cast<uint32_t>(std::bit_width(smallestSide)) + 1;
        return side < smallestSide ? 1u : std::min(levels, mostLevels);
    }

    void BloomPass::setSource(const Rhi::RenderTexture& scene)
    {
        const uint32_t levels = levelsFor(scene.extent());
        if (levels == 0) throw std::invalid_argument("BloomPass needs a source of at least 2 pixels");
        device_.waitIdle(); // frames in flight still read the old images
        down_.clear();
        up_.clear();
        downGroups_.clear();
        upGroups_.clear();

        Rhi::RenderTextureDesc desc;
        desc.colorFormat = Rhi::Format::Rgba16Float;
        Rhi::Extent extent = scene.extent();
        for (uint32_t i = 0; i < levels; ++i) {
            extent = half(extent);
            desc.extent = extent;
            down_.push_back(device_.createRenderTexture(desc));
            if (i + 1 < levels) up_.push_back(device_.createRenderTexture(desc)); // the last level has no image on the way up: it is where the way up starts from
        }
        // What each step reads.
        for (uint32_t i = 0; i < levels; ++i) {
            const Rhi::RenderTexture& from = i == 0 ? scene : *down_[i - 1];
            const Rhi::BindGroupEntry entry{0, nullptr, &from};
            downGroups_.push_back(device_.createBindGroup(*oneLayout_, {&entry, 1}));
        }
        for (uint32_t i = 0; i + 1 < levels; ++i) {
            const Rhi::RenderTexture& smaller = i + 2 < levels ? *up_[i + 1] : *down_[levels - 1];
            const Rhi::BindGroupEntry entries[] = {{0, nullptr, &smaller}, {1, nullptr, down_[i].get()}};
            upGroups_.push_back(device_.createBindGroup(*twoLayout_, entries));
        }
    }

    const Rhi::RenderTexture& BloomPass::result() const
    {
        if (down_.empty()) throw std::logic_error("BloomPass::result needs setSource first");
        return up_.empty() ? *down_.back() : *up_.front();
    }

    void BloomPass::record(Rhi::CommandList& commandList)
    {
        if (down_.empty()) throw std::logic_error("BloomPass::record needs setSource first");
        commandList.beginRegion("Bloom");
        // The way down: the first step keeps only the light above the threshold.
        for (size_t i = 0; i < down_.size(); ++i) {
            const DownPush push{threshold, knee, i == 0 ? 1u : 0u, 0.0f};
            commandList.beginRendering(*down_[i], {{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
            commandList.setPipeline(*downPipeline_);
            commandList.setBindGroup(0, *downGroups_[i]);
            commandList.pushConstants(&push, sizeof(push));
            commandList.draw(3);
            commandList.endRendering();
        }
        // The way up, from the second smallest level to the first.
        for (size_t i = up_.size(); i-- > 0;) {
            const UpPush push{tentRadius, {0.0f, 0.0f, 0.0f}};
            commandList.beginRendering(*up_[i], {{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
            commandList.setPipeline(*upPipeline_);
            commandList.setBindGroup(0, *upGroups_[i]);
            commandList.pushConstants(&push, sizeof(push));
            commandList.draw(3);
            commandList.endRendering();
        }
        commandList.endRegion();
    }

} // Lens::Internal

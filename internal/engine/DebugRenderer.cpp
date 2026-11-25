#include "engine/DebugRenderer.hpp"
#include "util/Log.hpp"

#include <algorithm>
#include "engine/FrameUniforms.hpp"

namespace Lens::Internal {

    DebugRenderer::DebugRenderer(Rhi::Device& device, const Rhi::RenderTexture& scene, uint32_t framesInFlight, const Rhi::BindGroupLayout& frameLayout)
    {
        LENS_LOG_BEGIN(debug, "DebugRenderer::DebugRenderer", device, scene, framesInFlight, frameLayout);
        Rhi::PipelineDesc pipeline;
        pipeline.shader = "debug";
        pipeline.colorFormat = scene.colorFormat();
        pipeline.depthFormat = scene.depthFormat();
        pipeline.depthTest = true;   // lines hide behind things...
        pipeline.depthWrite = false; // ...but do not hide anything themselves
        pipeline.topology = Rhi::Topology::Lines;
        pipeline.cull = Rhi::CullMode::None;
        pipeline.samples = scene.samples();
        pipeline.vertexLayout.stride = sizeof(DebugVertex);
        pipeline.vertexLayout.attributes = {
            {0, Rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(DebugVertex, x))},
            {1, Rhi::VertexFormat::UByte4Norm, static_cast<uint32_t>(offsetof(DebugVertex, r))},
        };
        pipeline.bindGroupLayouts = {&frameLayout};
        pipeline.uniformBlockSizes = {{0, 0, sizeof(FrameUniforms)}};
        pipeline_ = device.createPipeline(pipeline);

        for (uint32_t frame = 0; frame < framesInFlight; ++frame) {
            vertexBuffers_.push_back(device.createBuffer(
                    {static_cast<uint64_t>(DebugDrawImpl::maxVertices) * sizeof(DebugVertex), Rhi::BufferUsage::Vertex, Rhi::MemoryKind::CpuWritable}));
        }
        LENS_LOG_END(debug, "DebugRenderer::DebugRenderer");
    }

    uint32_t DebugRenderer::draw(Rhi::CommandList& commandList, uint32_t frame, const std::vector<DebugVertex>& vertices, const Rhi::BindGroup& frameGroup)
    {
        LENS_LOG_BEGIN(trace, "DebugRenderer::draw", commandList, frame, vertices, frameGroup);
        const size_t count = std::min(vertices.size(), DebugDrawImpl::maxVertices) & ~size_t{1}; // whole lines only
        if (count == 0 || frame >= vertexBuffers_.size()) {
            { LENS_LOG_END(trace, "DebugRenderer::draw", 0); return 0; }
        }
        vertexBuffers_[frame]->write(vertices.data(), static_cast<uint64_t>(count) * sizeof(DebugVertex));

        commandList.setPipeline(*pipeline_);
        commandList.setBindGroup(0, frameGroup);
        commandList.setVertexBuffer(*vertexBuffers_[frame]);
        commandList.draw(static_cast<uint32_t>(count));
        LENS_RETURN(trace, "DebugRenderer::draw", static_cast<uint32_t>(count / 2));
    }

} // Lens::Internal

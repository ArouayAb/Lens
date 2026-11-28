#pragma once

#include <lens/core/Immovable.hpp>
#include <memory>
#include <span>
#include "engine/frame/InstanceBuffers.hpp"
#include "engine/scene/ParticleSystem.hpp"
#include "engine/frame/PassCount.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // What the particles of a frame look like to the pass: the instances of every emitter one after the other, and where each emitter's start and end.
    struct ParticleDraw {
        std::span<const ParticleInstance> instances;
        std::span<const ParticleSystem::Batch> batches;
    };

    // Draws the particles: one draw call for each emitter, of squares that face the camera, blended as the emitter says. Every instance is two vec4s (see ParticleInstance), written into a buffer for the
    // frame in flight. There are two ways, for the two places the particles can go:
    //   in the scene pass, after the opaque things and the glass (`adapt`, `record`): tested against the depth buffer of the scene and put over it. This is the way when nothing blends frames;
    //   over a finished picture (`adaptOver`, `bindDepth`, `recordOver`): after temporal anti-aliasing, which would smear them (they have no velocity) and cannot tell them from what is behind them. They
    //   are tested against the depth image of the depth pass instead, in the shader, because that picture has no depth buffer.
    class ParticlePass : Immovable {
    public:
        // `frameLayout` is the layout of set 0 (the frame's uniforms). Everything given must outlive the pass.
        ParticlePass(Rhi::Device& device, const Rhi::BindGroupLayout& frameLayout, uint32_t framesInFlight);

        // Makes the pipelines for the image the particles are drawn into (its colour and depth format) and the sample count it has. Does nothing when they are the ones it has.
        void adapt(const Rhi::RenderTexture& image);

        // Makes the pipelines of the second way, for a picture of this colour format (one sample, no depth buffer). Does nothing when they are the ones it has.
        void adaptOver(Rhi::Format colorFormat);

        // The depth image (the depth pass's: the distance in front of the camera in the fourth channel) that the particles drawn over a picture are tested against. Call it again when the image is made
        // again. The GPU is waited for.
        void bindDepth(const Rhi::RenderTexture& depthNormals);

        // Records the draws of the second way into the pass that is open over the picture (`bindDepth` and `adaptOver` first). The numbers returned are as for `record`.
        PassCount recordOver(Rhi::CommandList& commandList, uint32_t frame, const Rhi::BindGroup& frameGroup, const ParticleDraw& draw);

        // Records the draws into the scene pass that is open. Returns the draws made, the particles drawn (as entitiesDrawn) and the emitters' particles (as entitiesSeen: the same, none is skipped).
        PassCount record(Rhi::CommandList& commandList, uint32_t frame, const Rhi::BindGroup& frameGroup, const ParticleDraw& draw);

        // The memory of the instance buffers.
        [[nodiscard]] uint64_t bytes() const { return instances_.bytes(); }

    private:
        [[nodiscard]] std::unique_ptr<Rhi::Pipeline> makePipeline(const Rhi::RenderTexture& image, Rhi::BlendMode blend) const;
        [[nodiscard]] std::unique_ptr<Rhi::Pipeline> makeOverPipeline(Rhi::Format colorFormat, Rhi::BlendMode blend) const;
        PassCount drawBatches(Rhi::CommandList& commandList, const ParticleDraw& draw, const Rhi::Pipeline& additive, const Rhi::Pipeline& alpha, const Rhi::BindGroup& frameGroup, const Rhi::BindGroup* depthGroup);

        Rhi::Device& device_;
        const Rhi::BindGroupLayout& frameLayout_;
        InstanceBuffers instances_;
        std::unique_ptr<Rhi::Pipeline> additive_;
        std::unique_ptr<Rhi::Pipeline> alpha_;
        Rhi::Format colorFormat_{Rhi::Format::Undefined};
        Rhi::Format depthFormat_{Rhi::Format::Undefined};
        uint32_t samples_{0};
        std::unique_ptr<Rhi::BindGroupLayout> depthLayout_;
        std::unique_ptr<Rhi::BindGroup> depthGroup_;
        std::unique_ptr<Rhi::Pipeline> overAdditive_;
        std::unique_ptr<Rhi::Pipeline> overAlpha_;
        Rhi::Format overFormat_{Rhi::Format::Undefined};
    };

    // What an instance looks like to the pipeline: two vec4s at the inputs 0 and 1 of particle.vert.
    [[nodiscard]] Rhi::InstanceLayout particleInstanceLayout();

} // Lens::Internal

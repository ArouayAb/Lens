#pragma once

#include <lens/core/Immovable.hpp>
#include <memory>
#include <span>
#include "engine/InstanceBuffers.hpp"
#include "engine/ParticleSystem.hpp"
#include "engine/PassCount.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // What the particles of a frame look like to the pass: the instances of every emitter one after the other, and where each emitter's start and end.
    struct ParticleDraw {
        std::span<const ParticleInstance> instances;
        std::span<const ParticleSystem::Batch> batches;
    };

    // Draws the particles into the scene's image, inside the scene pass, after the opaque things and the glass (so they are tested against the depth of the scene and put over it): one draw call for each
    // emitter, of squares that face the camera, blended as the emitter says. Every instance is two vec4s (see ParticleInstance), written into a buffer for the frame in flight.
    class ParticlePass : Immovable {
    public:
        // `frameLayout` is the layout of set 0 (the frame's uniforms). Everything given must outlive the pass.
        ParticlePass(Rhi::Device& device, const Rhi::BindGroupLayout& frameLayout, uint32_t framesInFlight);

        // Makes the pipelines for the image the particles are drawn into (its colour and depth format) and the sample count it has. Does nothing when they are the ones it has.
        void adapt(const Rhi::RenderTexture& image);

        // Records the draws into the scene pass that is open. Returns the draws made, the particles drawn (as entitiesDrawn) and the emitters' particles (as entitiesSeen: the same, none is skipped).
        PassCount record(Rhi::CommandList& commandList, uint32_t frame, const Rhi::BindGroup& frameGroup, const ParticleDraw& draw);

        // The memory of the instance buffers.
        [[nodiscard]] uint64_t bytes() const { return instances_.bytes(); }

    private:
        [[nodiscard]] std::unique_ptr<Rhi::Pipeline> makePipeline(const Rhi::RenderTexture& image, Rhi::BlendMode blend) const;

        Rhi::Device& device_;
        const Rhi::BindGroupLayout& frameLayout_;
        InstanceBuffers instances_;
        std::unique_ptr<Rhi::Pipeline> additive_;
        std::unique_ptr<Rhi::Pipeline> alpha_;
        Rhi::Format colorFormat_{Rhi::Format::Undefined};
        Rhi::Format depthFormat_{Rhi::Format::Undefined};
        uint32_t samples_{0};
    };

    // What an instance looks like to the pipeline: two vec4s at the inputs 0 and 1 of particle.vert.
    [[nodiscard]] Rhi::InstanceLayout particleInstanceLayout();

} // Lens::Internal

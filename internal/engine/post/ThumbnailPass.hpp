#pragma once

#include <lens/core/Immovable.hpp>
#include <memory>
#include <optional>
#include <span>
#include <vector>
#include "engine/frame/ToneMapping.hpp"
#include "engine/thumbnail/ThumbnailRing.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // The frame thumbnail (see ThumbnailRing): a small pass that reduces the scene, as the tone mapping will show it, to a grid of one colour per cell, and copies the grid into a buffer the CPU can read. It never waits for the
    // GPU: there is one buffer for each frame slot of the target, and the pixels of a frame are read when its slot comes round again, which the target only allows once the GPU is done with it.
    class ThumbnailPass : Immovable {
    public:
        // `sourceLayout` is the layout of the bind group the pass reads the scene from (the tone mapping's); `slots` is the target's frames in flight.
        ThumbnailPass(Rhi::Device& device, const Rhi::BindGroupLayout& sourceLayout, uint32_t slots);

        // Records the pass and the copy for `frame` into the buffer of `slot` (outside any pass). `source` binds the scene image at binding 0.
        void record(Rhi::CommandList& commandList, const Rhi::BindGroup& source, float exposureStops, ToneMapper mapper, uint32_t slot, uint64_t frame);

        // Takes the pixels that the last record for `slot` wrote into `pixels` (thumbnailBytes of them) and returns its frame, or nothing when the slot holds none. Call it only when the slot's frame is finished: right after the
        // target gave the slot out again.
        [[nodiscard]] std::optional<uint64_t> collect(uint32_t slot, std::span<uint8_t> pixels);

    private:
        // What the shader reads as push constants. Must match `Push` in thumbnail.frag.
        struct Push {
            float exposure;
            uint32_t mapper;
            float cell[2]; // the size of a cell in texture coordinates
        };

        std::unique_ptr<Rhi::RenderTexture> image_;
        std::unique_ptr<Rhi::Pipeline> pipeline_;
        std::vector<std::unique_ptr<Rhi::Buffer>> buffers_;
        std::vector<std::optional<uint64_t>> pending_; // the frame whose pixels each buffer holds, until collected
    };

} // Lens::Internal

#pragma once

#include <lens/core/Immovable.hpp>
#include <memory>
#include "engine/Environment.hpp"
#include "rhi/Device.hpp"
#include "util/Log.hpp"

namespace Lens::Internal {

    // Draws the two cubes of an Environment on the GPU: first the sky (from a few colours or from a picture), then, from it, the blurred copies for
    // rougher and rougher surfaces. Every face of every level is a small pass that draws one full-screen triangle. It is done once for an environment,
    // as part of the first frame that has it in the scene, and the cubes are readable from the passes that come after.
    class EnvironmentBuilder : Immovable {
    public:
        explicit EnvironmentBuilder(Rhi::Device& device);

        // Records the passes that fill the cubes of `environment` (the sky first, the levels after) and marks it built. Does nothing if it is built
        // already. Call it between frames' passes, never inside one.
        void build(Environment& environment, Rhi::CommandList& commandList);

        // Records the six passes that clear a cube of one colour (black), so that it can be read. The cube bound when a scene has no environment.
        void clear(Rhi::RenderTexture& cube, Rhi::CommandList& commandList);

    private:
        // What the shaders read as push constants. Must match `Push` in envsky.frag, envequirect.frag and envprefilter.frag.
        struct SkyPush {
            Vec4 zenith;
            Vec4 horizon;
            Vec4 ground;
            Vec4 sunGlow;    // rgb, then the strength
            Vec4 towardsSun; // xyz, then what multiplies everything
            uint32_t face[4];
        };
        struct PicturePush {
            Vec4 intensity; // x
            uint32_t face[4];
        };
        struct BlurPush {
            Vec4 roughness; // x
            uint32_t face[4];
        };

        [[nodiscard]] std::unique_ptr<Rhi::Pipeline> makePipeline(const char* shader, uint32_t pushSize, bool withTexture) const;

        Rhi::Device& device_;
        std::unique_ptr<Rhi::BindGroupLayout> layout_; // one texture, binding 0
        std::unique_ptr<Rhi::Pipeline> skyPipeline_;
        std::unique_ptr<Rhi::Pipeline> picturePipeline_;
        std::unique_ptr<Rhi::Pipeline> blurPipeline_;
    };

} // Lens::Internal

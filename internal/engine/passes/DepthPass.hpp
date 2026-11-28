#pragma once

#include <lens/core/Immovable.hpp>
#include <memory>
#include "engine/frame/PassCount.hpp"
#include "engine/passes/ScenePass.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // The depth image: the opaque things of the scene drawn again, with only their positions and normals, into images of one sample a pixel (the scene's own depth is anti-aliased, which no shader here can
    // read):
    //   the first: xy the normal in camera space (octahedral), z how much the surface reflects, w the distance in front of the camera (0 where nothing is drawn)
    //   the second, the velocity, when it is asked for (temporal anti-aliasing and motion blur need it, the others do not, and it costs: more instance data and one more image written by the same pass):
    //   where each point was in the last frame, as a step from where it is now (`uv + velocity`), in picture units (0 where nothing is drawn). It is worked out from the matrix each thing had in the
    //   last frame (ScenePass keeps them), and does not have the shift of temporal anti-aliasing in it.
    // The ambient occlusion, the reflections, the depth of field, the temporal anti-aliasing, the motion blur and the particles drawn after it all read it.
    class DepthPass : Immovable {
    public:
        // `frameLayout` is a layout of one uniform buffer at binding 0 (the frame's data: the camera and last frame's), used by the pass.
        DepthPass(Rhi::Device& device, const Rhi::BindGroupLayout& frameLayout);

        // Makes the images for a picture of this size, with the velocity image or without. Returns true if they are new ones (whatever reads `image()` has to read the new one); does nothing, and returns
        // false, for the size and kind it has. The GPU is waited for when they are replaced.
        bool adapt(Rhi::Extent extent, bool velocity);

        // Whether the image has the velocity.
        [[nodiscard]] bool hasVelocity() const noexcept { return velocity_; }

        // Records the pass (outside any pass that is open). `scene` has been prepared (ScenePass::prepare, with the motion on if the pass has the velocity) for this frame; `frameGroup` is a bind group of the layout given to the
        // constructor. Returns what it drew: the opaque things, not the glass, and not the cut-outs.
        PassCount record(Rhi::CommandList& commandList, ScenePass& scene, const Rhi::BindGroup& frameGroup);

        // The depth image, as above; its attachment 1 is the velocity, if it has it. Readable once record has run.
        [[nodiscard]] const Rhi::RenderTexture& image() const;

        // The memory of the images, in bytes.
        [[nodiscard]] uint64_t bytes() const noexcept { return bytes_; }

    private:
        Rhi::Device& device_;
        std::unique_ptr<Rhi::Pipeline> plainPipeline_;    // without the velocity
        std::unique_ptr<Rhi::Pipeline> velocityPipeline_; // with it
        std::unique_ptr<Rhi::RenderTexture> image_;
        bool velocity_{false};
        uint64_t bytes_{0};
    };

} // Lens::Internal

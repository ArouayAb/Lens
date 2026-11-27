#pragma once

#include <lens/core/Immovable.hpp>
#include <memory>
#include "engine/PassCount.hpp"
#include "engine/ScenePass.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // Ambient occlusion in screen space: how much of the sky above each pixel is hidden by what is near it. Three steps, each a pass into an image of its own the size of the picture:
    //   depth and normals  the opaque things of the scene again, with positions and normals only, one sample a pixel (the scene's own depth is anti-aliased, which no shader here can read)
    //   occlusion          sixteen points in a half sphere above each pixel, looked up in that depth
    //   blur               the 4 by 4 average of it, that does not cross the edge of a surface
    // The scene's shader multiplies the ambient light by the result.
    class AoPass : Immovable {
    public:
        // `frameLayout` is a layout of one uniform buffer at binding 0 (the frame's data: the camera), used by the depth and normals pass.
        AoPass(Rhi::Device& device, const Rhi::BindGroupLayout& frameLayout);

        // Makes the images for a picture of this size. Returns true if they are new ones (whatever binds `result()` has to bind the new one); does nothing, and returns false, for the size it has.
        // The GPU is waited for when they are replaced.
        bool adapt(Rhi::Extent extent);

        // What the pass needs of the camera and the settings.
        struct View {
            float projectionX;   // the projection matrix's [0][0]
            float projectionY;   // and [1][1] (negative: clip space points down)
            float radius;        // metres
            float intensity;
        };

        // Records the three passes (outside any pass that is open). `scene` has been prepared (ScenePass::prepare) for this frame; `frameGroup` is a bind group of the layout given to the constructor.
        // Returns what the depth and normals pass drew.
        // With `occlusion` false only the depth image is made (for the reflections, when ambient occlusion is off): the other two passes are not recorded.
        PassCount record(Rhi::CommandList& commandList, ScenePass& scene, const Rhi::BindGroup& frameGroup, const View& view, bool occlusion = true);

        // The depth image: xy the normal in camera space (octahedral), z how much the surface reflects, w the distance in front of the camera (0 where nothing is drawn). Readable once record has run.
        [[nodiscard]] const Rhi::RenderTexture& depthNormals() const;

        // The occlusion: white where nothing is hidden. Readable once record has run.
        [[nodiscard]] const Rhi::RenderTexture& result() const;

        // The memory of the images, in bytes.
        [[nodiscard]] uint64_t bytes() const noexcept { return bytes_; }

    private:
        struct Push {
            float projectionX;
            float projectionY;
            float radius;
            float intensity;
        };

        Rhi::Device& device_;
        std::unique_ptr<Rhi::BindGroupLayout> oneLayout_;
        std::unique_ptr<Rhi::BindGroupLayout> twoLayout_;
        std::unique_ptr<Rhi::Pipeline> normalsPipeline_;
        std::unique_ptr<Rhi::Pipeline> occlusionPipeline_;
        std::unique_ptr<Rhi::Pipeline> blurPipeline_;
        std::unique_ptr<Rhi::RenderTexture> normals_;   // xyz: normal in camera space, w: distance in front of the camera
        std::unique_ptr<Rhi::RenderTexture> raw_;       // the occlusion before the blur
        std::unique_ptr<Rhi::RenderTexture> blurred_;   // the result
        std::unique_ptr<Rhi::BindGroup> occlusionGroup_; // reads the normals
        std::unique_ptr<Rhi::BindGroup> blurGroup_;      // reads the raw occlusion and the normals
        uint64_t bytes_{0};
    };

} // Lens::Internal

#pragma once

#include <lens/core/Immovable.hpp>
#include <memory>
#include "engine/frame/ToneMapping.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // The last step of drawing a scene: reads the HDR image the scene was drawn into, applies the exposure and a tone curve, and writes the result
    // into the pass that is open (the window's, or a picture's). It draws one full-screen triangle with no vertex data.
    class ToneMapPass : Immovable {
    public:
        // The pass will draw into a target of the format and depth format of `target`. The device and the source must outlive it.
        ToneMapPass(Rhi::Device& device, const Rhi::RenderTarget& target);

        // The image to read. Call it again when the scene image is made again (the bind groups point to the old one). Without bloom or reflections, drawing uses this image only.
        void setSource(const Rhi::RenderTexture& scene);

        // The glow to add to the scene (see BloomPass): an image read with the same coordinates as the scene's, of any size. Call it again when either is made again, after setSource.
        void setBloom(const Rhi::RenderTexture& bloom);

        // The scene after the depth of field (see DofPass), to read instead of the sharp one. The same rules as setBloom.
        void setBlurred(const Rhi::RenderTexture& blurred);

        // The reflections to add (see SsrPass): light already weighted by how much each pixel reflects. The same rules as setBloom.
        void setReflections(const Rhi::RenderTexture& reflections);

        // Draws into the pass that is open on `commandList`. Needs setSource first. `exposureStops`: +1 doubles the light, -1 halves it. `bloom`: how much of the glow is added to the scene's light
        // (0: none, and then nothing of it is read: the glow need not exist); it needs setBloom first when it is more than 0. `reflections`: whether the reflections are added; it needs setReflections first. `blurred`: read the
        // scene after the depth of field instead of the sharp one; it needs setBlurred first.
        void draw(Rhi::CommandList& commandList, float exposureStops, ToneMapper mapper, float bloom = 0.0f, bool reflections = false, bool blurred = false, const ColorGrade& grade = {});

        // What a pass that reads the scene alone (no glow, no reflections) binds: the scene image, or the blurred one. The group belongs to this pass and is dropped when an input changes, so take it again
        // each frame. `layout()` is the layout of the group.
        [[nodiscard]] const Rhi::BindGroup& sceneBindings(bool blurred);
        [[nodiscard]] const Rhi::BindGroupLayout& layout() const noexcept { return *layout_; }

    private:
        void dropGroups();
        [[nodiscard]] std::unique_ptr<Rhi::BindGroup>& groupFor(bool blurred, bool withBloom, bool reflections);

        // What the shader reads as push constants. Must match `Push` in tonemap.frag.
        struct Push {
            float exposure;
            uint32_t mapper;
            float bloom;
            float reflections; // 1 to add them, 0 not
            float grade[4];    // contrast, saturation, warmth, vignette
            float vignette[4]; // where the vignette starts, and three that are not used
        };

        Rhi::Device& device_;
        std::unique_ptr<Rhi::BindGroupLayout> layout_;
        std::unique_ptr<Rhi::Pipeline> pipeline_;
        // The groups for every choice of what is added: [blurred][with bloom][with reflections]. An input that is not added is bound to the scene image, which the shader multiplies by 0. Made when first
        // needed, and all dropped when an input changes (the caller has waited for the GPU by then, as for a new scene image).
        std::unique_ptr<Rhi::BindGroup> groups_[2][2][2];
        const Rhi::RenderTexture* scene_{nullptr};
        const Rhi::RenderTexture* bloom_{nullptr};
        const Rhi::RenderTexture* reflections_{nullptr};
        const Rhi::RenderTexture* blurred_{nullptr};
    };

} // Lens::Internal

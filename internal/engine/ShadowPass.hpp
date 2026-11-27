#pragma once

#include "engine/PassCount.hpp"
#include <lens/core/Immovable.hpp>
#include <lens/Settings.hpp>
#include <memory>
#include <optional>
#include <vector>
#include "engine/AssetsImpl.hpp"
#include "engine/Frustum.hpp"
#include "engine/Lights.hpp"
#include "engine/SceneImpl.hpp"
#include "engine/ShadowMath.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // How many pixels one side of the shadow map has for a quality. Without shadows the map is one pixel: something is there to bind.
    [[nodiscard]] constexpr uint32_t shadowMapResolution(ShadowQuality quality)
    {
        switch (quality) {
            case ShadowQuality::Off: return 1;
            case ShadowQuality::Low: return 1024;
            case ShadowQuality::Medium: return 2048;
            case ShadowQuality::High: return 4096;
        }
        return 1;
    }

    // The shadows of the sun. The meshes that cast shadows are drawn, seen from the sun, into a depth texture (the shadow map) that the scene pass reads.
    // A frame does it in two steps: prepare() works out who casts and how the sun's view is fitted around them, so that the frame's uniforms can hold it;
    // record() then draws the map.
    class ShadowPass : Immovable {
    public:
        explicit ShadowPass(Rhi::Device& device);

        // Makes the map the size the quality asks for. Returns true if it was made again: whatever binds the map has to bind the new one. Then the GPU is
        // waited for, because frames in flight still read the old map.
        bool adapt(ShadowQuality quality);

        // Works out this frame's shadow: every mesh that is drawn and is not see-through casts, and the sun's view is fitted around them. With shadows off
        // nothing is collected.
        //
        // With `view` (what the camera sees), a caster whose shadow cannot fall on anything in it is left out of the drawing: a shadow falls along the sun's light, so a thing matters only if, seen along
        // the light, it overlaps the view (widened by what the shader's filter and its offset along the surface can reach). The map is still fitted around all the casters, so what it holds where
        // it is looked at does not change: a picture with the culling is the same picture. Null keeps every caster.
        void prepare(ShadowQuality quality, const SceneImpl& scene, const AssetsImpl& assets, const FrameLights& lights, const Frustum* view = nullptr);

        // What the sun's view was fitted with, or null when nothing is in shadow this frame (shadows off, no sun, nothing casting). After prepare().
        [[nodiscard]] const DirectionalShadow* shadow() const noexcept { return shadow_ ? &*shadow_ : nullptr; }

        // Draws the map: cleared to "nothing in the way", then the casters. With shadows off, the one-pixel map is only cleared, once, so that it can be read
        // like a real one; after that this does nothing.
        // Returns what it drew (nothing when it only cleared the map).
        PassCount record(Rhi::CommandList& commandList, ShadowQuality quality);

        [[nodiscard]] const Rhi::RenderTexture& map() const noexcept { return *map_; }

    private:
        struct Caster {
            Mat4 model; // where the object is in the world
            const Mesh* mesh;
            Bounds bounds; // the box it takes up in the world
        };
        // What the shadow pipeline takes per object: the sun's view and projection times the object's model matrix. Must match `Push` in shadow.vert.
        struct Push {
            Mat4 lightModel;
        };

        void createMap(uint32_t resolution);
        // Drops the casters whose shadow cannot fall on anything `view` sees (see prepare). After the sun's view has been fitted.
        void cullToView(const Frustum& view, const FrameLights& lights);

        Rhi::Device& device_;
        std::unique_ptr<Rhi::Pipeline> pipeline_; // draws meshes into the map, with no colour
        std::unique_ptr<Rhi::RenderTexture> map_; // depth only
        bool needsClear_{true};                   // a map that is not drawn every frame (no shadows) is cleared once, so it can be read
        std::vector<Caster> casters_;
        uint32_t seen_{0}; // the entities with a mesh that prepare() looked at, casting or not
        std::optional<DirectionalShadow> shadow_;
    };

} // Lens::Internal

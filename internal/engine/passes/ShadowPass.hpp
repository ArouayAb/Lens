#pragma once

#include "engine/frame/PassCount.hpp"
#include <lens/core/Immovable.hpp>
#include <lens/app/Settings.hpp>
#include <array>
#include <memory>
#include <optional>
#include <vector>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/geometry/Frustum.hpp"
#include "engine/scene/GroupIndex.hpp"
#include "engine/geometry/LodSelection.hpp"
#include "engine/frame/InstanceBuffers.hpp"
#include "engine/lighting/Lights.hpp"
#include "engine/scene/SceneImpl.hpp"
#include "engine/geometry/ShadowMath.hpp"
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

    // A shadow is seen blurred and from far, so it can use coarser levels of detail than the picture does: the pixels of error it allows are this many times those of the picture.
    inline constexpr float shadowLodTolerance = 2.0f;

    // What the pass needs to know of the frame to cut the camera's view into cascades.
    struct ShadowView {
        ShadowCamera camera;
        uint32_t cascades{3};   // how many slices (1 to 4)
        float distance{100.0f}; // how far in front of the camera shadows reach (and no further than the camera's far plane)
        bool cull{true};        // false: every caster is drawn into every cascade
        LodView lod{};          // the levels of detail the casters are drawn at (a shadow is coarse, so the view tolerates more error than the picture does)
    };

    // The cascades of a frame, as the shader reads them.
    struct ShadowSet {
        uint32_t count{0};
        std::array<ShadowCascade, maxShadowCascades> cascades{};
        float distance{0};      // where the last cascade ends
    };

    // The shadows of the sun, in cascades. The camera's view is cut into slices by distance (near ones are small, so their shadow map has many pixels for each metre; far ones are big and
    // coarse), and the meshes that cast shadows are drawn, seen from the sun, into a depth texture (the shadow map) that the scene pass reads: one tile of it for each cascade, a map of 2 by 2
    // tiles (a single cascade has all of it). A frame does it in two steps: prepare() works out who casts into which cascade and how the sun's view is fitted for each, so that the frame's
    // uniforms can hold it; record() then draws the map.
    class ShadowPass : Immovable {
    public:
        // `framesInFlight` is the number of frames the target has under way at once: the pass keeps a buffer of instance data for each.
        ShadowPass(Rhi::Device& device, uint32_t framesInFlight);

        // Makes the map the size the quality asks for. Returns true if it was made again: whatever binds the map has to bind the new one. Then the GPU is
        // waited for, because frames in flight still read the old map.
        bool adapt(ShadowQuality quality);

        // Works out this frame's shadows: every mesh that is drawn and is not see-through casts, into the cascades it can shadow something in. With shadows off nothing is collected.
        //
        // A caster whose shadow cannot fall on anything in a cascade's slice is left out of that cascade: a shadow falls along the sun's light, so a thing matters only if, seen along the light, it
        // overlaps the slice (widened by what the shader's filter and its offset along the surface can reach). The picture is the same as with every caster in every cascade (`view.cull` false).
        void prepare(ShadowQuality quality, const ShadowView& view, const SceneImpl& scene, const AssetsImpl& assets, const FrameLights& lights);

        // The cascades this frame was fitted with, or null when nothing is in shadow (shadows off, no sun, nothing casting, no view). After prepare().
        [[nodiscard]] const ShadowSet* shadows() const noexcept { return shadows_ ? &*shadows_ : nullptr; }

        // Draws the map: cleared to "nothing in the way", then the casters of each cascade into its tile. With shadows off, the one-pixel map is only cleared, once, so that it can be read
        // like a real one; after that this does nothing.
        // Returns what it drew (nothing when it only cleared the map).
        //
        // With `instancing` the casters that share a mesh are drawn together, one draw call for each mesh in each cascade with an instance for each caster; without, one for each caster. `frame` is
        // the frame in flight.
        PassCount record(Rhi::CommandList& commandList, ShadowQuality quality, uint32_t frame, bool instancing = true);

        [[nodiscard]] const Rhi::RenderTexture& map() const noexcept { return *map_; }

        // How many casters are drawn into a cascade this frame (after prepare()). 0 for a cascade that does not exist.
        [[nodiscard]] uint32_t castersIn(uint32_t cascade) const noexcept { return cascade < maxShadowCascades ? static_cast<uint32_t>(cascadeCasters_[cascade].size()) : 0u; }

    private:
        struct Caster {
            Mat4 model; // where the object is in the world
            const Mesh* mesh;
            Bounds bounds; // the box it takes up in the world
            size_t level;  // the level of detail it is drawn at
        };
        // The casters that share a mesh in a cascade, drawn in one call. The matrices (the sun's view and projection of the cascade times each caster's model matrix, which shadow.vert reads as the
        // per-instance data) are written into one buffer in the order of the groups.
        struct Group {
            const Mesh* mesh;
            size_t level;
            uint32_t count;
            uint32_t first;
            uint32_t cursor;
        };

        void createMap(uint32_t resolution);

        Rhi::Device& device_;
        std::unique_ptr<Rhi::Pipeline> pipeline_; // draws meshes into the map, with no colour
        std::unique_ptr<Rhi::RenderTexture> map_; // depth only
        bool needsClear_{true};                   // a map that is not drawn every frame (no shadows) is cleared once, so it can be read
        std::vector<Caster> casters_;
        std::array<std::vector<uint32_t>, maxShadowCascades> cascadeCasters_; // for each cascade, which casters are drawn into it
        std::vector<Group> groups_;               // the groups of every cascade, one cascade after the other
        std::array<uint32_t, maxShadowCascades + 1> cascadeGroups_{}; // where the groups of each cascade start in `groups_` (and where the last ends)
        std::vector<uint32_t> casterGroup_; // for each caster of the cascade that is being grouped, the group it is in
        GroupIndex groupIndex_;
        std::vector<Mat4> instanceData_;
        InstanceBuffers instanceBuffers_;
        uint32_t seen_{0}; // the entities with a mesh that prepare() looked at, casting or not
        std::optional<ShadowSet> shadows_;
    };

} // Lens::Internal

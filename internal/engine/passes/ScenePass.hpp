#pragma once

#include "engine/passes/SceneRecords.hpp"
#include "engine/geometry/Frustum.hpp"
#include "engine/frame/PassCount.hpp"
#include <array>
#include <lens/core/Immovable.hpp>
#include <lens/core/Math.hpp>
#include <memory>
#include <vector>
#include "engine/assets/AssetsImpl.hpp"
#include "engine/scene/DebugDrawImpl.hpp"
#include "engine/passes/DebugRenderer.hpp"
#include "engine/scene/GroupIndex.hpp"
#include "engine/frame/InstanceBuffers.hpp"
#include "engine/geometry/LodSelection.hpp"
#include "engine/passes/ParticlePass.hpp"
#include "engine/frame/RenderSettings.hpp"
#include "engine/scene/SceneImpl.hpp"
#include "rhi/CommandList.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // What the scene is cleared to, and the picture before anything is drawn: the colour of the sky, in linear light.
    inline constexpr std::array<float, 4> backgroundColor{0.02f, 0.02f, 0.05f, 1.0f};

    // The picture of the world: every entity with a Transform and a MeshRenderer, the sky behind them and the debug lines over them, drawn in HDR (16-bit
    // floats, so light brighter than 1 is kept) into a render texture the size of the target, anti-aliased with the renderer's sample count. The tone mapping
    // pass reads that image afterwards. The pass makes the image and the pipelines again when the size, the sample count or the format changes.
    class ScenePass : Immovable {
    public:
        // What drawing the scene cost and made.
        using Drawn = PassCount;

        // What the pass needs to know about the frame it draws.
        struct Frame {
            uint32_t index;                                   // the frame in flight
            const Rhi::BindGroup& group;                      // set 0: the frame's uniforms, the shadow map and the cubes of the environment
            Vec3 cameraPosition;                              // blended things are drawn from the farthest to the nearest to it
            bool sky;                                         // draw the sky behind everything (the scene has an environment)
            const Frustum* frustum{nullptr};                  // what the camera sees: what is entirely outside it is not drawn. Null draws everything
            bool instancing{true};                            // objects with the same mesh and material are drawn together, in one call. Off: a call for each object
            const std::vector<DebugVertex>* debugLines;       // drawn into the scene, or null
            const ParticleDraw* particles{nullptr};           // the particles, drawn after the glass, or null
            uint64_t number{0};                               // which frame this is, counting from 1 (the matrices of the last frame are those of number - 1)
            bool motion{false};                               // keep the matrices of this frame, and write the instance data that has the last frame's too (recordDepthNormals with the motion): for the passes that follow motion
            LodView lod{};                                    // how far each mesh is drawn with fewer triangles (maxPixelError 0: never)
            const SceneTopics* topics{nullptr};               // where the choices of the pass are told (see SceneRecords.hpp), or null
        };

        // `frameLayout` is the layout of set 0, the one the frame's group has. Everything given must outlive the pass.
        ScenePass(Rhi::Device& device, const AssetsImpl& assets, const Rhi::BindGroupLayout& frameLayout, uint32_t framesInFlight, Rhi::Extent extent,
                  const RenderSettings& settings);

        // Makes the image again if the extent or the format changed, and the pipelines too if the sample count or the format did. Returns true if the image
        // is a new one: whatever reads it has to read the new one. Then the GPU is waited for, because frames in flight still use the old image.
        bool adapt(Rhi::Extent extent, const RenderSettings& settings);

        [[nodiscard]] const Rhi::RenderTexture& image() const noexcept { return *image_; }

        // The particle pass, made the first time it is asked for: the scene pass draws the particles inside itself with it, and the renderer draws them over the picture of the temporal anti-aliasing.
        [[nodiscard]] ParticlePass& particlePass();

        // What the particles of the last record drew (nothing if there were none).
        [[nodiscard]] const PassCount& particlesDrawn() const noexcept { return particlesDrawn_; }

        // Draws the scene into the image: the opaque things in any order (the depth buffer sorts them out), the sky, then the blended things, farthest first,
        // because each needs what is behind it already in the image. State is only set again when it changes.
        //
        // With instancing the opaque things are grouped by their mesh and material, and each group is one draw call: the model matrices of the whole frame are written into one buffer, in the order of
        // the groups (the groups in the order their first member comes in the scene), and a group draws its part of it. Blended things are not grouped (their order matters): each is a draw of its own.
        Drawn record(Rhi::CommandList& commandList, const SceneImpl& scene, const Frame& frame);

        // Does the first half of `record` alone: looks through the scene, groups the opaque things and writes the instance data. `record` does it itself when it was not done for the frame; a pass
        // that wants the same opaque things before the scene (the depth and normals of the ambient occlusion) calls it first, and then `recordDepthNormals`.
        void prepare(const SceneImpl& scene, const Frame& frame);
        // Whether `prepare` has been done for the frame that `record` has not drawn yet.
        [[nodiscard]] bool isPrepared() const noexcept { return prepared_; }
        // Whether the prepared frame has the motion: the matrices of the last frame next to those of this one.
        [[nodiscard]] bool hasMotion() const noexcept { return prepared_ && motion_; }

        // Draws the opaque things of the prepared frame (not the glass, and not the cut-outs) with `pipeline`, in the pass that is open, with `group` at set 0. The pipeline must read nothing at set 1, and
        // take the instance layout of the matrices (`withMotion` false) or the motion instance layout, the matrix of each thing and its matrix of the last frame (`withMotion` true, which needs `prepare`
        // with `Frame::motion` on). Needs `prepare` first.
        PassCount recordDepthNormals(Rhi::CommandList& commandList, const Rhi::Pipeline& pipeline, const Rhi::BindGroup& group, bool withMotion);

    private:
        void createImage(Rhi::Extent extent, const RenderSettings& settings);
        void createPipelines(const RenderSettings& settings);
        [[nodiscard]] const Rhi::Pipeline& pipelineFor(const Material& material) const noexcept;

        Rhi::Device& device_;
        const AssetsImpl& assets_;
        const Rhi::BindGroupLayout& frameLayout_;
        uint32_t framesInFlight_;
        std::unique_ptr<Rhi::RenderTexture> image_;
        // The mesh pipelines: opaque or blended (alpha mixing, no depth writes), each with back faces culled or drawn (double-sided materials).
        std::unique_ptr<Rhi::Pipeline> pipelines_[2][2]; // [blended][doubleSided]
        // A see-through thing waiting to be drawn after the others, farthest first. The list is kept between frames.
        struct Blended {
            Mat4 model;
            const Mesh* mesh;
            const Material* material;
            float distance;
            size_t level;
        };
        std::vector<Blended> blended_;
        // The opaque things of a frame, and the groups they fall into. All of these keep their room from one frame to the next, so a frame that is no bigger than the one before allocates nothing.
        struct Group {
            const Mesh* mesh;
            size_t level;     // the level of detail of the mesh the group is drawn at
            const Material* material;
            uint32_t count;   // how many things are in it
            uint32_t first;   // where its matrices begin in the instance buffer
            uint32_t cursor;  // how many have been placed (while the buffer is being filled)
        };
        struct OpaqueItem {
            Mat4 model;
            Mat4 previous; // its model matrix in the last frame (the same one when it was not drawn then)
            uint32_t group;
            float fade;    // see fadeIn and fadeOut: 1 for a thing that is not changing level
        };
        // The model matrix an entity had the last time it was drawn, and in which frame (indexed by the entity's number): what the motion of a thing is worked out from.
        struct PreviousModel {
            Mat4 model;
            uint64_t frame{0};
        };
        std::vector<PreviousModel> previousModels_;
        std::vector<OpaqueItem> items_;
        std::vector<Group> groups_;
        GroupIndex groupIndex_;
        std::vector<SceneInstance> instanceData_; // what is written to the instance buffer: the groups' matrices one after the other, then the blended things'
        InstanceBuffers instanceBuffers_;
        std::vector<MotionInstance> motionData_;     // the same order as the opaque part of instanceData_, with the previous matrices
        InstanceBuffers motionBuffers_;
        const Rhi::Buffer* motionBuffer_{nullptr};   // this frame's, after a prepare with `motion` on
        const Rhi::Buffer* instanceBuffer_{nullptr}; // this frame's, after prepare; null when there is nothing to draw
        bool prepared_{false};
        bool motion_{false};                         // the prepared frame has the motion data
        uint32_t seen_{0};
        std::unique_ptr<Rhi::Pipeline> skyPipeline_;     // the background
        uint32_t pipelineSamples_{0};                    // the sample count the pipelines were made for
        std::unique_ptr<DebugRenderer> debug_;           // made the first time debug lines are drawn
        std::unique_ptr<ParticlePass> particles_;        // made the first time particles are drawn
        PassCount particlesDrawn_;
    };

} // Lens::Internal

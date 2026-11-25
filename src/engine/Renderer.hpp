#pragma once

#include <lens/core/Immovable.hpp>
#include <lens/core/Math.hpp>
#include <memory>
#include <vector>
#include "engine/AssetsImpl.hpp"
#include "engine/SceneImpl.hpp"
#include "rhi/Device.hpp"

namespace Lens::Internal {

    // Data that is the same for every object in a frame. Must match `FrameData` in mesh.vert / mesh.frag.
    struct FrameUniforms {
        Mat4 view;
        Mat4 projection;
        Vec4 lightDirection; // direction the light travels; w is unused
    };

    // Data that changes per object, sent with the draw call. Must match `Push` in mesh.vert.
    struct MeshPushConstants {
        Mat4 model;
    };

    // Draws a scene into a render target: every entity with a Transform and a MeshRenderer, seen through the
    // scene's active camera and lit by its directional light. It only knows the rhi interface, never a graphics API.
    class Renderer : Immovable {
    public:
        // The device, target and assets must outlive the renderer.
        Renderer(Rhi::Device& device, Rhi::RenderTarget& target, const AssetsImpl& assets);

        // Draws and presents one frame. Does nothing if the target cannot be drawn to right now.
        void drawFrame(const SceneImpl& scene);

    private:
        // What each frame in flight owns: its uniform buffer and the bind group that points to it.
        struct FrameResources {
            std::unique_ptr<Rhi::Buffer> uniforms;
            std::unique_ptr<Rhi::BindGroup> bindGroup;
        };

        void updateUniforms(uint32_t frame, const SceneImpl& scene);

        Rhi::RenderTarget& target_;
        const AssetsImpl& assets_;
        std::unique_ptr<Rhi::BindGroupLayout> frameLayout_; // set 0: per-frame uniforms
        std::unique_ptr<Rhi::Pipeline> pipeline_;
        std::vector<FrameResources> frames_;
    };

} // Lens::Internal

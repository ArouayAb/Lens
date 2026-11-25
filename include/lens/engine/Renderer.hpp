#pragma once

#include <glm/glm.hpp>
#include <lens/common/Immovable.hpp>
#include <lens/engine/Camera.hpp>
#include <lens/engine/Mesh.hpp>
#include <lens/rhi/Device.hpp>
#include <memory>
#include <vector>

namespace Lens::Engine {

    // Data that is the same for every object in a frame. Must match `FrameData` in mesh.vert / mesh.frag.
    struct FrameUniforms {
        glm::mat4 view;
        glm::mat4 projection;
        glm::vec4 lightDirection; // direction the light travels; w is unused
    };

    // Data that changes per object, sent with the draw call. Must match `Push` in mesh.vert.
    struct MeshPushConstants {
        glm::mat4 model;
    };

    // Draws the scene into a render target. A prototype: the scene is fixed. It only knows the rhi interface,
    // never a graphics API.
    class Renderer : Immovable {
    public:
        // The device and the target must outlive the renderer.
        Renderer(Rhi::Device& device, Rhi::RenderTarget& target);

        // The time (in seconds) the animation shows. The application advances it; headless tools can fix it.
        void setTime(double seconds) noexcept { time_ = seconds; }

        // Draws and presents one frame. Does nothing if the target cannot be drawn to right now.
        void drawFrame();

    private:
        // What each frame in flight owns: its uniform buffer and the bind group that points to it.
        struct FrameResources {
            std::unique_ptr<Rhi::Buffer> uniforms;
            std::unique_ptr<Rhi::BindGroup> bindGroup;
        };

        void updateUniforms(uint32_t frame);
        [[nodiscard]] double sceneTime() const;

        Rhi::RenderTarget& target_;
        Camera camera_;
        std::unique_ptr<Mesh> cube_;
        std::unique_ptr<Rhi::Texture> texture_;
        std::unique_ptr<Rhi::BindGroupLayout> frameLayout_;    // set 0: per-frame uniforms
        std::unique_ptr<Rhi::BindGroupLayout> materialLayout_; // set 1: the texture
        std::unique_ptr<Rhi::Pipeline> pipeline_;
        std::vector<FrameResources> frames_;
        std::unique_ptr<Rhi::BindGroup> materialGroup_;
        double time_{0.0};
    };

} // Lens::Engine

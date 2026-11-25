#include <lens/engine/Renderer.hpp>

#include <glm/gtc/matrix_transform.hpp>
#include <lens/engine/Camera.hpp>

namespace Lens::Engine {

    Renderer::Renderer(Rhi::Device& device, Rhi::RenderTarget& target, const Assets& assets) :
        target_(target),
        assets_(assets)
    {
        // Set 0 holds what is the same for the whole frame; set 1 (the material) comes from the assets.
        frameLayout_ = device.createBindGroupLayout({{
            {0, Rhi::BindingType::UniformBuffer, Rhi::ShaderStage::Vertex | Rhi::ShaderStage::Fragment},
        }});

        pipeline_ = device.createPipeline({
            .shader = "mesh",
            .colorFormat = target.colorFormat(),
            .depthFormat = target.depthFormat(),
            .depthTest = true,
            .cull = Rhi::CullMode::Back,
            .bindGroupLayouts = {frameLayout_.get(), &assets.materialLayout()},
            .pushConstantSize = sizeof(MeshPushConstants),
            .pushConstantStages = Rhi::ShaderStage::Vertex,
        });

        // One uniform buffer per frame in flight, so the CPU can write the next frame's data while the GPU
        // still reads the previous one.
        for (uint32_t i = 0; i < target.framesInFlight(); ++i) {
            FrameResources frame;
            frame.uniforms = device.createBuffer(
                    {sizeof(FrameUniforms), Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuWritable});
            const Rhi::BindGroupEntry entry{0, frame.uniforms.get(), nullptr};
            frame.bindGroup = device.createBindGroup(*frameLayout_, {&entry, 1});
            frames_.push_back(std::move(frame));
        }
    }

    void Renderer::updateUniforms(uint32_t frame, const Scene& scene)
    {
        const Rhi::Extent extent = target_.extent();
        const float aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);

        // The camera: the scene's active camera entity, or a default viewpoint when there is none.
        Camera camera;
        const Entity cameraEntity = scene.activeCamera();
        if (scene.valid(cameraEntity) && scene.has<Transform>(cameraEntity) && scene.has<CameraComponent>(cameraEntity)) {
            const Transform& transform = scene.get<Transform>(cameraEntity);
            const CameraComponent& settings = scene.get<CameraComponent>(cameraEntity);
            camera.position = transform.position;
            camera.target = transform.position + transform.forward();
            camera.up = transform.up();
            camera.fovYDegrees = settings.fovYDegrees;
            camera.nearPlane = settings.nearPlane;
            camera.farPlane = settings.farPlane;
        }

        // The light: the first directional light in the scene, or a default direction.
        glm::vec3 lightDirection(-0.5f, -1.0f, -0.3f);
        for (const auto [entity, light] : scene.registry().view<const DirectionalLight>().each()) {
            lightDirection = light.direction;
            break;
        }

        FrameUniforms uniforms{};
        uniforms.view = camera.view();
        uniforms.projection = camera.projection(aspect);
        uniforms.lightDirection = glm::vec4(glm::normalize(lightDirection), 0.0f);
        frames_[frame].uniforms->write(&uniforms, sizeof(uniforms));
    }

    void Renderer::drawFrame(const Scene& scene)
    {
        Rhi::CommandList* commandList = target_.beginFrame();
        if (commandList == nullptr) {
            return; // minimized or being resized: skip this frame
        }

        const uint32_t frame = target_.frameIndex();
        updateUniforms(frame, scene);

        commandList->beginRendering({{0.02f, 0.02f, 0.05f, 1.0f}, 1.0f});
        commandList->setPipeline(*pipeline_);
        commandList->setBindGroup(0, *frames_[frame].bindGroup);

        // Draw everything that has a place and a mesh. The depth buffer sorts out what hides what, so the order
        // does not matter. The material is only rebound when it changes.
        const Rhi::BindGroup* boundMaterial = nullptr;
        for (const auto [entity, transform, renderer] : scene.registry().view<const Transform, const MeshRenderer>().each()) {
            if (!renderer.mesh.valid()) {
                continue;
            }
            const Material& material = assets_.material(renderer.material.valid() ? renderer.material : assets_.defaultMaterial());
            if (&material.bindGroup() != boundMaterial) {
                commandList->setBindGroup(1, material.bindGroup());
                boundMaterial = &material.bindGroup();
            }

            const MeshPushConstants push{transform.matrix()};
            commandList->pushConstants(&push, sizeof(push));
            assets_.mesh(renderer.mesh).draw(*commandList);
        }

        commandList->endRendering();
        target_.endFrame();
    }

} // Lens::Engine

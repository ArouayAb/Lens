#include <lens/engine/Renderer.hpp>

#include <cmath>
#include <cstdlib>
#include <glm/gtc/matrix_transform.hpp>

namespace Lens::Engine {

    Renderer::Renderer(Rhi::Device& device, Rhi::RenderTarget& target) : target_(target)
    {
        cube_ = std::make_unique<Mesh>(device, makeCube());

        const ImageData checkerboard = makeCheckerboard();
        texture_ = device.createTexture({checkerboard.width, checkerboard.height, Rhi::Format::Rgba8Srgb},
                                        checkerboard.pixels.data());

        // Set 0 holds what is the same for the whole frame, set 1 what belongs to the object's material.
        frameLayout_ = device.createBindGroupLayout({{
            {0, Rhi::BindingType::UniformBuffer, Rhi::ShaderStage::Vertex | Rhi::ShaderStage::Fragment},
        }});
        materialLayout_ = device.createBindGroupLayout({{
            {0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment},
        }});

        pipeline_ = device.createPipeline({
            .shader = "mesh",
            .colorFormat = target.colorFormat(),
            .depthFormat = target.depthFormat(),
            .depthTest = true,
            .cull = Rhi::CullMode::Back,
            .bindGroupLayouts = {frameLayout_.get(), materialLayout_.get()},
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

        const Rhi::BindGroupEntry textureEntry{0, nullptr, texture_.get()};
        materialGroup_ = device.createBindGroup(*materialLayout_, {&textureEntry, 1});
    }

    // Test hook: LENS_FIXED_TIME=<seconds> freezes the animation so captured frames are reproducible.
    double Renderer::sceneTime() const
    {
        if (const char* fixed = std::getenv("LENS_FIXED_TIME")) {
            return std::strtod(fixed, nullptr);
        }
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count();
    }

    void Renderer::updateUniforms(uint32_t frame)
    {
        const Rhi::Extent extent = target_.extent();
        const float aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);

        FrameUniforms uniforms{};
        uniforms.view = camera_.view();
        uniforms.projection = camera_.projection(aspect);
        uniforms.lightDirection = glm::vec4(glm::normalize(glm::vec3(-0.5f, -1.0f, -0.3f)), 0.0f);
        frames_[frame].uniforms->write(&uniforms, sizeof(uniforms));
    }

    void Renderer::drawFrame()
    {
        Rhi::CommandList* commandList = target_.beginFrame();
        if (commandList == nullptr) {
            return; // minimized or being resized: skip this frame
        }

        const uint32_t frame = target_.frameIndex();
        updateUniforms(frame);

        commandList->beginRendering({{0.02f, 0.02f, 0.05f, 1.0f}, 1.0f});
        commandList->setPipeline(*pipeline_);
        commandList->setBindGroup(0, *frames_[frame].bindGroup);
        commandList->setBindGroup(1, *materialGroup_);

        // The scene: a spinning cube, a small cube circling it, and a flat slab as the floor.
        const auto t = static_cast<float>(sceneTime());
        const glm::mat4 identity(1.0f);
        const glm::mat4 spinning = glm::rotate(identity, t * 0.9f, glm::normalize(glm::vec3(0.3f, 1.0f, 0.2f)));
        const glm::vec3 orbit(2.2f * std::cos(t), 0.4f * std::sin(2.0f * t), 2.2f * std::sin(t));
        const glm::mat4 circling = glm::translate(identity, orbit) *
                                   glm::rotate(identity, -2.0f * t, glm::vec3(0.0f, 1.0f, 0.0f)) *
                                   glm::scale(identity, glm::vec3(0.4f));
        const glm::mat4 floor = glm::translate(identity, glm::vec3(0.0f, -1.3f, 0.0f)) *
                                glm::scale(identity, glm::vec3(7.0f, 0.1f, 7.0f));

        for (const glm::mat4& model : {spinning, circling, floor}) {
            const MeshPushConstants push{model};
            commandList->pushConstants(&push, sizeof(push));
            cube_->draw(*commandList);
        }

        commandList->endRendering();
        target_.endFrame();
    }

} // Lens::Engine

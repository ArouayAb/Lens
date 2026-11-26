#include "engine/EnvironmentBuilder.hpp"
#include "util/Log.hpp"

#include <algorithm>

namespace Lens::Internal {

    EnvironmentBuilder::EnvironmentBuilder(Rhi::Device& device) : device_(device)
    {
        LENS_LOG_BEGIN(debug, "EnvironmentBuilder::EnvironmentBuilder", device);
        layout_ = device.createBindGroupLayout({{{0, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
        // The pipelines are made when first needed (most scenes have no environment, and most that have one use only one kind of sky).
        LENS_LOG_END(debug, "EnvironmentBuilder::EnvironmentBuilder");
    }

    std::unique_ptr<Rhi::Pipeline> EnvironmentBuilder::makePipeline(const char* shader, uint32_t pushSize, bool withTexture) const
    {
        LENS_LOG_BEGIN(debug, "EnvironmentBuilder::makePipeline", shader, pushSize, withTexture);
        Rhi::PipelineDesc desc;
        desc.shader = shader;
        desc.colorFormat = Rhi::Format::Rgba16Float;
        desc.depthFormat = Rhi::Format::Undefined;
        desc.depthTest = false;
        desc.depthWrite = false;
        desc.cull = Rhi::CullMode::None;
        desc.vertexLayout.none = true;
        if (withTexture) desc.bindGroupLayouts = {layout_.get()};
        desc.pushConstantSize = pushSize;
        desc.pushConstantStages = Rhi::ShaderStage::Fragment;
        LENS_RETURN(debug, "EnvironmentBuilder::makePipeline", device_.createPipeline(desc));
    }

    void EnvironmentBuilder::build(Environment& environment, Rhi::CommandList& commandList)
    {
        LENS_LOG_BEGIN(debug, "EnvironmentBuilder::build", environment, commandList);
        if (environment.built()) {
            LENS_RETURN_VOID(debug, "EnvironmentBuilder::build");
        }
        commandList.beginRegion("Environment");

        // The sky, a face at a time.
        if (environment.sky().has_value()) {
            if (!skyPipeline_) skyPipeline_ = makePipeline("envsky", sizeof(SkyPush), false);
            const SkyDesc& sky = *environment.sky();
            const Vec3 towards = length(sky.sunDirection) > 1e-6f ? normalize(sky.sunDirection) * -1.0f : Vec3{0.0f, 0.0f, 0.0f};
            for (uint32_t face = 0; face < 6; ++face) {
                const SkyPush push{
                        {sky.zenith.r, sky.zenith.g, sky.zenith.b, 0.0f},
                        {sky.horizon.r, sky.horizon.g, sky.horizon.b, 0.0f},
                        {sky.ground.r, sky.ground.g, sky.ground.b, 0.0f},
                        {sky.sunGlow.r, sky.sunGlow.g, sky.sunGlow.b, sky.sunGlowStrength},
                        {towards.x, towards.y, towards.z, sky.intensity},
                        {face, 0, 0, 0}};
                commandList.beginRendering(environment.skyCube(), face, 0, {});
                commandList.setPipeline(*skyPipeline_);
                commandList.pushConstants(&push, sizeof(push));
                commandList.draw(3);
                commandList.endRendering();
            }
        } else {
            if (!picturePipeline_) picturePipeline_ = makePipeline("envequirect", sizeof(PicturePush), true);
            const Rhi::BindGroupEntry entry{0, nullptr, environment.equirect()};
            environment.setEquirectGroup(device_.createBindGroup(*layout_, {&entry, 1}));
            for (uint32_t face = 0; face < 6; ++face) {
                const PicturePush push{{environment.intensity(), 0.0f, 0.0f, 0.0f}, {face, 0, 0, 0}};
                commandList.beginRendering(environment.skyCube(), face, 0, {});
                commandList.setPipeline(*picturePipeline_);
                commandList.setBindGroup(0, *environment.equirectGroup());
                commandList.pushConstants(&push, sizeof(push));
                commandList.draw(3);
                commandList.endRendering();
            }
        }

        // The blurred copies: level 0 is the sky itself (roughness 0), the last is the roughest.
        if (!blurPipeline_) blurPipeline_ = makePipeline("envprefilter", sizeof(BlurPush), true);
        const Rhi::BindGroupEntry entry{0, nullptr, &environment.skyCube()};
        environment.setSkyGroup(device_.createBindGroup(*layout_, {&entry, 1}));
        for (uint32_t level = 0; level < environmentSpecularLevels; ++level) {
            const float roughness = static_cast<float>(level) / static_cast<float>(environmentSpecularLevels - 1);
            for (uint32_t face = 0; face < 6; ++face) {
                const BlurPush push{{roughness, 0.0f, 0.0f, 0.0f}, {face, 0, 0, 0}};
                commandList.beginRendering(environment.specularCube(), face, level, {});
                commandList.setPipeline(*blurPipeline_);
                commandList.setBindGroup(0, *environment.skyGroup());
                commandList.pushConstants(&push, sizeof(push));
                commandList.draw(3);
                commandList.endRendering();
            }
        }
        commandList.endRegion();
        environment.markBuilt();
        LENS_LOG_END(debug, "EnvironmentBuilder::build");
    }

    void EnvironmentBuilder::clear(Rhi::RenderTexture& cube, Rhi::CommandList& commandList)
    {
        LENS_LOG_BEGIN(debug, "EnvironmentBuilder::clear", cube, commandList);
        for (uint32_t face = 0; face < 6; ++face) {
            commandList.beginRendering(cube, face, 0, {{0.0f, 0.0f, 0.0f, 1.0f}, 1.0f});
            commandList.endRendering();
        }
        LENS_LOG_END(debug, "EnvironmentBuilder::clear");
    }

} // Lens::Internal

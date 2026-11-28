// Tests of ParticlePass: the draws of the particles, one for each emitter, on the null backend (the pictures are in tests/api/ParticleDraw.test.cpp).
#include <doctest/doctest.h>

#include "engine/frame/FrameUniforms.hpp"
#include "engine/passes/ParticlePass.hpp"
#include "rhi/null/NullDevice.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    struct Fixture {
        Rhi::Null::NullDevice device;
        std::unique_ptr<Rhi::BindGroupLayout> layout;
        std::unique_ptr<Rhi::Buffer> uniforms;
        std::unique_ptr<Rhi::BindGroup> group;
        std::unique_ptr<Rhi::RenderTexture> image;
        std::unique_ptr<Rhi::OffscreenTarget> target = device.createOffscreenTarget({32, 32});

        Fixture()
        {
            layout = device.createBindGroupLayout({{{0, Rhi::BindingType::UniformBuffer, Rhi::ShaderStage::Vertex | Rhi::ShaderStage::Fragment}}});
            uniforms = device.createBuffer({sizeof(FrameUniforms), Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuWritable}, nullptr);
            const Rhi::BindGroupEntry entry{0, uniforms.get(), nullptr};
            group = device.createBindGroup(*layout, {&entry, 1});
            Rhi::RenderTextureDesc desc;
            desc.extent = {32, 32};
            desc.depthFormat = Rhi::Format::Depth32Float;
            image = device.createRenderTexture(desc);
        }

        PassCount record(ParticlePass& pass, const ParticleDraw& draw)
        {
            Rhi::CommandList* commands = target->beginFrame();
            REQUIRE(commands != nullptr);
            commands->beginRendering(*image, {});
            const PassCount drawn = pass.record(*commands, 0, *group, draw);
            commands->endRendering();
            target->endFrame();
            return drawn;
        }
    };

} // namespace

TEST_CASE("the instance layout is two vec4s at the inputs 0 and 1, 32 bytes")
{
    const Rhi::InstanceLayout layout = particleInstanceLayout();
    CHECK(layout.stride == 32);
    REQUIRE(layout.attributes.size() == 2);
    CHECK(layout.attributes[0].location == 0);
    CHECK(layout.attributes[1].location == 1);
    CHECK(layout.attributes[1].offset == 16);
}

TEST_CASE("nothing is drawn without particles or before the pipelines are made, and the pipelines are made once for an image")
{
    Fixture f;
    ParticlePass pass(f.device, *f.layout, 2);
    std::vector<ParticleInstance> instances(10);
    std::vector<ParticleSystem::Batch> batches{{ParticleBlend::Additive, 0, 10}};
    CHECK(f.record(pass, {instances, batches}).drawCalls == 0); // no adapt yet
    pass.adapt(*f.image);
    const size_t pipelines = f.device.stats().pipelines;
    CHECK(pipelines >= 2);
    pass.adapt(*f.image);
    CHECK(f.device.stats().pipelines == pipelines);
    CHECK(f.record(pass, {{}, {}}).drawCalls == 0);
}

TEST_CASE("particles drawn over a picture need the depth image and the pipelines first, make one draw for each emitter, and draw over what the picture has")
{
    Fixture f;
    ParticlePass pass(f.device, *f.layout, 2);
    Rhi::RenderTextureDesc picture;
    picture.extent = {32, 32};
    const auto over = f.device.createRenderTexture(picture); // the picture the particles go over: one sample, no depth buffer
    Rhi::RenderTextureDesc depthDesc;
    depthDesc.extent = {32, 32};
    depthDesc.extraColorFormats = {Rhi::Format::Rg16Float};
    const auto depth = f.device.createRenderTexture(depthDesc);
    std::vector<ParticleInstance> instances(30);
    std::vector<ParticleSystem::Batch> batches{{ParticleBlend::Additive, 0, 10}, {ParticleBlend::Alpha, 10, 20}};

    Rhi::CommandList* commands = f.target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering(*over, {});
    commands->endRendering();
    commands->beginRendering(*depth, {});
    commands->endRendering();
    CHECK_THROWS_AS(pass.recordOver(*commands, 0, *f.group, {instances, batches}), std::logic_error);
    pass.adaptOver(Rhi::Format::Rgba16Float);
    CHECK_THROWS_AS(pass.recordOver(*commands, 0, *f.group, {instances, batches}), std::logic_error); // no depth image yet
    pass.bindDepth(*depth);
    const size_t pipelines = f.device.stats().pipelines;
    pass.adaptOver(Rhi::Format::Rgba16Float);
    CHECK(f.device.stats().pipelines == pipelines); // made once for a format

    Rhi::RenderingDesc keep;
    keep.keepColor = true;
    commands->beginRendering(*over, keep);
    const PassCount drawn = pass.recordOver(*commands, 0, *f.group, {instances, batches});
    commands->endRendering();
    CHECK(drawn.drawCalls == 2);
    CHECK(drawn.entitiesDrawn == 30);
    CHECK(drawn.triangles == 60);
    f.target->endFrame();
}

TEST_CASE("one instanced draw for each emitter, with the blend of each, and the particles counted")
{
    Fixture f;
    ParticlePass pass(f.device, *f.layout, 2);
    pass.adapt(*f.image);
    std::vector<ParticleInstance> instances(30);
    std::vector<ParticleSystem::Batch> batches{{ParticleBlend::Additive, 0, 10}, {ParticleBlend::Alpha, 10, 15}, {ParticleBlend::Additive, 25, 5}};
    const size_t drawsBefore = f.device.stats().draws;
    const PassCount drawn = f.record(pass, {instances, batches});
    CHECK(drawn.drawCalls == 3);
    CHECK(drawn.entitiesDrawn == 30);
    CHECK(drawn.triangles == 60);
    CHECK(f.device.stats().draws - drawsBefore == 3);
    CHECK(f.device.stats().instances >= 30);
    CHECK(pass.bytes() > 0);
}

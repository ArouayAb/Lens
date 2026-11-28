// Tests of AoPass: the ambient occlusion's two passes, counted on the null backend (the picture is in tests/api/AmbientOcclusion.test.cpp).
#include <doctest/doctest.h>

#include "engine/screenspace/AoPass.hpp"
#include "engine/passes/DepthPass.hpp"
#include "engine/scene/EntitySystem.hpp"
#include "engine/frame/FrameUniforms.hpp"
#include "rhi/null/NullDevice.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    struct Fixture {
        Rhi::Null::NullDevice device;
        AssetsImpl assets{device};
        EntityTypeRegistry registry;
        SceneImpl scene{assets, registry};
        std::unique_ptr<Rhi::BindGroupLayout> uniformsLayout;
        std::unique_ptr<Rhi::BindGroupLayout> frameLayout;
        std::unique_ptr<Rhi::Buffer> uniforms;
        std::unique_ptr<Rhi::BindGroup> uniformsGroup;
        std::unique_ptr<Rhi::BindGroup> frameGroup;
        std::unique_ptr<Rhi::RenderTexture> shadow, cube, occlusion;
        std::unique_ptr<Rhi::OffscreenTarget> target = device.createOffscreenTarget({64, 48});
        std::unique_ptr<ScenePass> scenePass;

        Fixture()
        {
            const Rhi::ShaderStage both = Rhi::ShaderStage::Vertex | Rhi::ShaderStage::Fragment;
            uniformsLayout = device.createBindGroupLayout({{{0, Rhi::BindingType::UniformBuffer, both}}});
            frameLayout = device.createBindGroupLayout({{{0, Rhi::BindingType::UniformBuffer, both}, {1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment},
                                                         {2, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, {3, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment},
                                                         {4, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, {5, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment},
                                                         {6, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
            uniforms = device.createBuffer({sizeof(FrameUniforms), Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuWritable}, nullptr);
            const Rhi::BindGroupEntry one{0, uniforms.get(), nullptr};
            uniformsGroup = device.createBindGroup(*uniformsLayout, {&one, 1});
            scenePass = std::make_unique<ScenePass>(device, assets, *frameLayout, 2, Rhi::Extent{64, 48}, RenderSettings{});
            (void)frameGroup;
        }

        void addCube(MaterialHandle material = {})
        {
            scene.setMesh(scene.createEntity("Cube"), assets.cube(), material);
        }

        ScenePass::Frame sceneFrame() { return ScenePass::Frame{0, *uniformsGroup, {0, 0, 5}, false, nullptr, true, nullptr, nullptr, 1, true}; }
    };

    const AoPass::View view{1.7f, -3.0f, 0.5f, 1.0f};

} // namespace

TEST_CASE("the images are made for a depth image once, and again for another size, and nothing can be recorded or read before they exist")
{
    Fixture f;
    DepthPass depth(f.device, *f.uniformsLayout);
    AoPass pass(f.device);
    CHECK_THROWS_AS(static_cast<void>(pass.result()), std::logic_error);
    CHECK(pass.bytes() == 0);
    depth.adapt({64, 48}, false);
    const size_t textures = f.device.stats().renderTextures;
    CHECK(pass.adapt(depth.image()));
    CHECK(f.device.stats().renderTextures == textures + 2); // the occlusion, its blur
    CHECK_FALSE(pass.adapt(depth.image()));
    CHECK(f.device.stats().renderTextures == textures + 2);
    CHECK(pass.result().extent() == Rhi::Extent{64, 48});
    CHECK(pass.bytes() == 64ull * 48ull * 8); // the two occlusion images
    depth.adapt({128, 96}, false);
    CHECK(pass.adapt(depth.image()));
    CHECK(pass.result().extent() == Rhi::Extent{128, 96});
}

TEST_CASE("recording is two passes: the occlusion and the blur, each one triangle that covers the picture, reading the depth image")
{
    Fixture f;
    DepthPass depth(f.device, *f.uniformsLayout);
    depth.adapt({64, 48}, false);
    AoPass pass(f.device);
    Rhi::CommandList* commands = f.target->beginFrame();
    REQUIRE(commands != nullptr);
    CHECK_THROWS_AS(pass.record(*commands, view), std::logic_error); // no images yet
    pass.adapt(depth.image());
    f.addCube();
    f.scenePass->prepare(f.scene, f.sceneFrame());
    depth.record(*commands, *f.scenePass, *f.uniformsGroup); // the depth image is drawn first, by its own pass
    const size_t passes = f.device.stats().renderTexturePasses;
    const size_t draws = f.device.stats().unindexedDraws;
    const size_t pushed = f.device.stats().pushConstantBytes;
    pass.record(*commands, view);
    CHECK(f.device.stats().renderTexturePasses - passes == 2);
    CHECK(f.device.stats().unindexedDraws - draws == 2);
    CHECK(f.device.stats().pushConstantBytes - pushed == 16); // the occlusion's radius and intensity and the projection; the blur has none
    f.target->endFrame();
}

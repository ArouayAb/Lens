// Tests of AoPass: the ambient occlusion's three passes, counted on the null backend (the picture is in tests/api/AmbientOcclusion.test.cpp).
#include <doctest/doctest.h>

#include "engine/AoPass.hpp"
#include "engine/EntitySystem.hpp"
#include "engine/FrameUniforms.hpp"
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
                                                         {4, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, {5, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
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

        ScenePass::Frame sceneFrame() { return ScenePass::Frame{0, *uniformsGroup, {0, 0, 5}, false, nullptr, true, nullptr}; }
    };

    const AoPass::View view{1.7f, -3.0f, 0.5f, 1.0f};

} // namespace

TEST_CASE("the images are made for a size once, and again for another, and nothing can be recorded or read before they exist")
{
    Fixture f;
    AoPass pass(f.device, *f.uniformsLayout);
    CHECK_THROWS_AS(static_cast<void>(pass.result()), std::logic_error);
    CHECK(pass.bytes() == 0);
    const size_t textures = f.device.stats().renderTextures;
    CHECK(pass.adapt({64, 48}));
    CHECK(f.device.stats().renderTextures == textures + 3); // depth and normals, the occlusion, its blur
    CHECK_FALSE(pass.adapt({64, 48}));
    CHECK(f.device.stats().renderTextures == textures + 3);
    CHECK(pass.result().extent() == Rhi::Extent{64, 48});
    CHECK(pass.bytes() == 64ull * 48ull * (12 + 8));
    CHECK(pass.adapt({128, 96}));
    CHECK(pass.result().extent() == Rhi::Extent{128, 96});
}

TEST_CASE("recording is three passes: the depth and normals of the opaque things, the occlusion, and the blur, and the glass and the cut-outs are left out")
{
    Fixture f;
    AoPass pass(f.device, *f.uniformsLayout);
    pass.adapt({64, 48});
    MaterialDesc glass;
    glass.alphaMode = AlphaMode::Blend;
    MaterialDesc cutout;
    cutout.alphaMode = AlphaMode::Mask;
    f.addCube();
    f.addCube();
    f.addCube(f.assets.addMaterial(glass, "glass"));
    f.addCube(f.assets.addMaterial(cutout, "cutout"));

    f.scenePass->prepare(f.scene, f.sceneFrame());
    Rhi::CommandList* commands = f.target->beginFrame();
    REQUIRE(commands != nullptr);
    const size_t passes = f.device.stats().renderTexturePasses;
    const PassCount drawn = pass.record(*commands, *f.scenePass, *f.uniformsGroup, view);
    CHECK(f.device.stats().renderTexturePasses - passes == 3);
    CHECK(drawn.drawCalls == 1);      // the two plain cubes share a draw; the glass and the cut-out are not in the depth
    CHECK(drawn.entitiesDrawn == 2);
    CHECK(drawn.entitiesSeen == 4);
    f.target->endFrame();
}

TEST_CASE("the scene pass needs to have been prepared to draw its depth, and is prepared again for every frame")
{
    Fixture f;
    AoPass pass(f.device, *f.uniformsLayout);
    pass.adapt({64, 48});
    f.addCube();
    Rhi::CommandList* commands = f.target->beginFrame();
    REQUIRE(commands != nullptr);
    CHECK_THROWS_AS(pass.record(*commands, *f.scenePass, *f.uniformsGroup, view), std::logic_error);
    f.target->endFrame();
}

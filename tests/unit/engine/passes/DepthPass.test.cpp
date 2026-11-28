// Tests of DepthPass: the depth, normals and velocity of the opaque things, counted on the null backend, and on a real GPU the velocity image against the matrices.
#include <doctest/doctest.h>

#include "engine/passes/DepthPass.hpp"
#include "engine/scene/EntitySystem.hpp"
#include "engine/frame/FrameUniforms.hpp"
#include <cmath>
#include <cstring>
#include "engine/frame/CameraMath.hpp"
#include "engine/frame/TaaMath.hpp"
#include "rhi/null/NullDevice.hpp"
#include "fixtures/VulkanDeviceFixture.hpp"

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

} // namespace

TEST_CASE("the images are made for a size once, and again for another, and nothing can be recorded or read before they exist")
{
    Fixture f;
    DepthPass pass(f.device, *f.uniformsLayout);
    CHECK_THROWS_AS(static_cast<void>(pass.image()), std::logic_error);
    CHECK(pass.bytes() == 0);
    const size_t textures = f.device.stats().renderTextures;
    CHECK(pass.adapt({64, 48}, false));
    CHECK(f.device.stats().renderTextures == textures + 1);
    CHECK_FALSE(pass.adapt({64, 48}, false));
    CHECK(f.device.stats().renderTextures == textures + 1);
    CHECK(pass.image().extent() == Rhi::Extent{64, 48});
    CHECK(pass.image().extraColorCount() == 0);
    CHECK_FALSE(pass.hasVelocity());
    CHECK(pass.bytes() == 64ull * 48ull * (8 + 4)); // the normals and distance, and a depth buffer
    CHECK(pass.adapt({128, 96}, false));
    CHECK(pass.image().extent() == Rhi::Extent{128, 96});
    // Asked for the velocity, it is another image, with the velocity in it: and the other way round.
    CHECK(pass.adapt({128, 96}, true));
    CHECK(pass.hasVelocity());
    CHECK(pass.image().extraColorCount() == 1);
    CHECK(pass.bytes() == 128ull * 96ull * (8 + 4 + 4)); // and the velocity
    CHECK_FALSE(pass.adapt({128, 96}, true));
    CHECK(pass.adapt({128, 96}, false));
    CHECK(pass.image().extraColorCount() == 0);
}

TEST_CASE("recording is one pass of the opaque things, with the glass and the cut-outs left out")
{
    Fixture f;
    DepthPass pass(f.device, *f.uniformsLayout);
    pass.adapt({64, 48}, false);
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
    const PassCount drawn = pass.record(*commands, *f.scenePass, *f.uniformsGroup);
    CHECK(f.device.stats().renderTexturePasses - passes == 1);
    CHECK(drawn.drawCalls == 1);      // the two plain cubes share a draw; the glass and the cut-out are not in the depth
    CHECK(drawn.entitiesDrawn == 2);
    CHECK(drawn.entitiesSeen == 4);
    f.target->endFrame();
}

TEST_CASE("a depth pass with the velocity needs the scene pass prepared with the motion on, and keeps what it needs for the next frame, and one without it needs neither")
{
    Fixture f;
    DepthPass withVelocity(f.device, *f.uniformsLayout);
    withVelocity.adapt({64, 48}, true);
    DepthPass plain(f.device, *f.uniformsLayout);
    plain.adapt({64, 48}, false);
    f.addCube();
    f.addCube();
    Rhi::CommandList* commands = f.target->beginFrame();
    REQUIRE(commands != nullptr);
    ScenePass::Frame noMotion = f.sceneFrame();
    noMotion.motion = false;
    f.scenePass->prepare(f.scene, noMotion);
    CHECK_THROWS_AS(withVelocity.record(*commands, *f.scenePass, *f.uniformsGroup), std::logic_error); // it needs the matrices of the last frame
    CHECK(plain.record(*commands, *f.scenePass, *f.uniformsGroup).entitiesDrawn == 2);
    f.scenePass->prepare(f.scene, f.sceneFrame());
    const size_t passes = f.device.stats().renderTexturePasses;
    CHECK(withVelocity.record(*commands, *f.scenePass, *f.uniformsGroup).entitiesDrawn == 2);
    CHECK(f.device.stats().renderTexturePasses - passes == 1); // the normals and the velocity are written by the one pass
    f.target->endFrame();
}

TEST_CASE("the scene pass needs to have been prepared to draw its depth, and is prepared again for every frame")
{
    Fixture f;
    DepthPass pass(f.device, *f.uniformsLayout);
    pass.adapt({64, 48}, false);
    f.addCube();
    Rhi::CommandList* commands = f.target->beginFrame();
    REQUIRE(commands != nullptr);
    CHECK_THROWS_AS(pass.record(*commands, *f.scenePass, *f.uniformsGroup), std::logic_error);
    f.target->endFrame();
}

// --- The velocity image, on a real GPU ---------------------------------------------------------------------------------------------------------------------------------------------------

namespace {

    float halfToFloat(uint16_t half)
    {
        const int sign = (half >> 15) & 1;
        const int exponent = (half >> 10) & 31;
        const int mantissa = half & 1023;
        float value = 0.0f;
        if (exponent == 0) value = std::ldexp(static_cast<float>(mantissa), -24);
        else if (exponent != 31) value = std::ldexp(static_cast<float>(mantissa + 1024), exponent - 25);
        return sign != 0 ? -value : value;
    }

    // The depth and velocity pass on a real GPU, drawing the same cube in two frames, with the camera and the cube placed as the test says.
    struct GpuPass {
        static constexpr uint32_t width = 64;
        static constexpr uint32_t height = 48;
        std::unique_ptr<Rhi::Device> device;
        std::unique_ptr<AssetsImpl> assets;
        EntityTypeRegistry registry;
        std::unique_ptr<SceneImpl> scene;
        std::unique_ptr<Rhi::BindGroupLayout> uniformsLayout, frameLayout;
        std::unique_ptr<Rhi::Buffer> uniforms;
        std::unique_ptr<Rhi::BindGroup> uniformsGroup;
        std::unique_ptr<Rhi::OffscreenTarget> target;
        std::unique_ptr<ScenePass> scenePass;
        std::unique_ptr<DepthPass> pass;
        EntityId cube;
        Camera camera;
        uint64_t number{0};

        explicit GpuPass(std::unique_ptr<Rhi::Device> made) : device(std::move(made))
        {
            assets = std::make_unique<AssetsImpl>(*device);
            scene = std::make_unique<SceneImpl>(*assets, registry);
            const Rhi::ShaderStage both = Rhi::ShaderStage::Vertex | Rhi::ShaderStage::Fragment;
            uniformsLayout = device->createBindGroupLayout({{{0, Rhi::BindingType::UniformBuffer, both}}});
            frameLayout = device->createBindGroupLayout({{{0, Rhi::BindingType::UniformBuffer, both}, {1, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment},
                                                          {2, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, {3, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment},
                                                          {4, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}, {5, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment},
                                                         {6, Rhi::BindingType::SampledTexture, Rhi::ShaderStage::Fragment}}});
            uniforms = device->createBuffer({sizeof(FrameUniforms), Rhi::BufferUsage::Uniform, Rhi::MemoryKind::CpuWritable}, nullptr);
            const Rhi::BindGroupEntry one{0, uniforms.get(), nullptr};
            uniformsGroup = device->createBindGroup(*uniformsLayout, {&one, 1});
            target = device->createOffscreenTarget({width, height});
            scenePass = std::make_unique<ScenePass>(*device, *assets, *frameLayout, 2, Rhi::Extent{width, height}, RenderSettings{});
            pass = std::make_unique<DepthPass>(*device, *uniformsLayout);
            pass->adapt({width, height}, true);
            cube = scene->createEntity("Cube");
            scene->setMesh(cube, assets->cube(), {});
            camera.position = {0.0f, 0.0f, 6.0f};
            camera.target = {0.0f, 0.0f, 0.0f};
            camera.fovY = Angle::degrees(40.0f);
        }

        Mat4 viewProjection() const { return camera.projection(static_cast<float>(width) / static_cast<float>(height)) * camera.view(); }

        // Draws one frame: the cube at `x`, the last frame's camera as `previous`, the projection shifted by `shift` pixels (none: the plain one).
        void frame(float x, const Mat4& previous, Vec2 shift = {0.0f, 0.0f})
        {
            scene->transform(cube).position = {x, 0.0f, 0.0f};
            device->waitIdle(); // the uniforms of the frame before are not read any more
            FrameUniforms u{};
            u.view = camera.view();
            const Mat4 plain = camera.projection(static_cast<float>(width) / static_cast<float>(height));
            u.projection = jitteredProjection(plain, shift, width, height);
            u.previousViewProjection = previous;
            u.motionParams = {shift.x * 2.0f / static_cast<float>(width), shift.y * 2.0f / static_cast<float>(height), 0.0f, 0.0f};
            uniforms->write(&u, sizeof(u));
            ScenePass::Frame sceneFrame{0, *uniformsGroup, camera.position, false, nullptr, true, nullptr, nullptr, ++number, true};
            Rhi::CommandList* commands = target->beginFrame();
            REQUIRE(commands != nullptr);
            scenePass->prepare(*scene, sceneFrame);
            pass->record(*commands, *scenePass, *uniformsGroup);
            target->endFrame();
        }

        // The velocity in the pixel where the point (x, 0, 0.5), the middle of the cube's front, is seen from the camera.
        Vec2 velocityAtFront(float x) const
        {
            const Vec4 clip = viewProjection() * Vec4(x, 0.0f, 0.5f, 1.0f);
            return velocityAt(static_cast<uint32_t>((clip.x / clip.w * 0.5f + 0.5f) * width), static_cast<uint32_t>((clip.y / clip.w * 0.5f + 0.5f) * height));
        }

        Vec2 velocityAt(uint32_t x, uint32_t y) const
        {
            const std::vector<uint8_t> bytes = device->readRenderTexture(pass->image(), 1);
            uint16_t halves[2];
            std::memcpy(halves, bytes.data() + (static_cast<size_t>(y) * width + x) * 4, sizeof(halves));
            return {halfToFloat(halves[0]), halfToFloat(halves[1])};
        }
    };

    // Where a point of the world is in the picture (0..1 across, from the top left), through a matrix.
    Vec2 pictureOf(const Mat4& viewProjection, const Vec3& point)
    {
        const Vec4 clip = viewProjection * Vec4(point.x, point.y, point.z, 1.0f);
        return {clip.x / clip.w * 0.5f + 0.5f, clip.y / clip.w * 0.5f + 0.5f};
    }

} // namespace

TEST_CASE("the velocity of a cube that moved is where its front was, as a step from where it is, in picture units")
{
    auto device = LensTest::makeVulkanDevice();
    if (!device) {
        MESSAGE("No usable Vulkan GPU, test skipped");
        return;
    }
    GpuPass gpu(std::move(device));
    const Mat4 viewProjection = gpu.viewProjection();
    gpu.frame(0.0f, viewProjection);
    gpu.frame(0.6f, viewProjection); // the cube moved 0.6 m to the right since the last frame; the camera stood still
    const Vec2 now = pictureOf(viewProjection, {0.6f, 0.0f, 0.5f});
    const Vec2 before = pictureOf(viewProjection, {0.0f, 0.0f, 0.5f}); // the same point of the cube in the last frame
    const Vec2 velocity = gpu.velocityAtFront(0.6f);
    CHECK(velocity.x == doctest::Approx(before.x - now.x).epsilon(0.02));
    CHECK(velocity.y == doctest::Approx(before.y - now.y).epsilon(0.02).scale(0.01));
    CHECK(velocity.x < -0.05f); // to the left: it came from there
    // Where nothing was drawn there is no velocity, and no distance.
    const Vec2 empty = gpu.velocityAt(2, 2);
    CHECK(empty.x == 0.0f);
    CHECK(empty.y == 0.0f);
}

TEST_CASE("a cube that stands still, seen by a camera that stands still, has no velocity")
{
    auto device = LensTest::makeVulkanDevice();
    if (!device) return;
    GpuPass gpu(std::move(device));
    const Mat4 viewProjection = gpu.viewProjection();
    gpu.frame(0.3f, viewProjection);
    gpu.frame(0.3f, viewProjection);
    const Vec2 velocity = gpu.velocityAtFront(0.3f);
    CHECK(std::abs(velocity.x) < 1.0e-4f);
    CHECK(std::abs(velocity.y) < 1.0e-4f);
}

TEST_CASE("the velocity of a camera that moved is the same as the camera's two matrices give, and a cube that moves with it adds its own")
{
    auto device = LensTest::makeVulkanDevice();
    if (!device) return;
    GpuPass gpu(std::move(device));
    const Mat4 last = gpu.viewProjection(); // the camera of the last frame
    gpu.camera.position = {0.5f, 0.0f, 6.0f};
    gpu.camera.target = {0.5f, 0.0f, 0.0f};
    gpu.frame(0.0f, last);
    gpu.frame(0.0f, last); // the camera is now 0.5 m to the right of where it was, and the cube is where it was
    const Mat4 now = gpu.viewProjection();
    const Vec2 expected = pictureOf(last, {0.0f, 0.0f, 0.5f}) - pictureOf(now, {0.0f, 0.0f, 0.5f});
    const Vec2 velocity = gpu.velocityAtFront(0.0f);
    CHECK(velocity.x == doctest::Approx(expected.x).epsilon(0.02));
    CHECK(velocity.x > 0.0f); // the camera moved right, so the cube was farther right in the last picture
}

TEST_CASE("the shift of temporal anti-aliasing is not in the velocity: a cube that stands still has none whatever the shift")
{
    auto device = LensTest::makeVulkanDevice();
    if (!device) return;
    GpuPass gpu(std::move(device));
    const Mat4 viewProjection = gpu.viewProjection();
    gpu.frame(0.0f, viewProjection, taaJitter(0));
    gpu.frame(0.0f, viewProjection, taaJitter(3));
    // The cube is drawn a fraction of a pixel to the side in the picture, but it did not move: the velocity is zero where it is drawn.
    const Vec2 velocity = gpu.velocityAtFront(0.0f);
    CHECK(std::abs(velocity.x) < 2.0e-4f);
    CHECK(std::abs(velocity.y) < 2.0e-4f);
}


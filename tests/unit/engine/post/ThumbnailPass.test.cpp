// Tests of ThumbnailPass: the small pass that reduces the scene to the frame thumbnail and copies it to a buffer the CPU reads when the frame's slot comes round again. On the null backend the use of the interface is
// checked; on a real GPU the pixels are compared with the curves of ToneMapping.cpp, as for the tone mapping itself.
#include <doctest/doctest.h>

#include <cmath>
#include <vector>
#include "engine/post/ThumbnailPass.hpp"
#include "engine/post/ToneMapPass.hpp"
#include "rhi/null/NullDevice.hpp"
#include "fixtures/VulkanDeviceFixture.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    // The pieces a thumbnail needs: a target, a scene image to read, the tone mapping that hands out the bind group, and the pass.
    struct Rig {
        Rhi::Device& device;
        std::unique_ptr<Rhi::OffscreenTarget> target;
        std::unique_ptr<Rhi::RenderTexture> scene;
        std::unique_ptr<ToneMapPass> toneMap;
        std::unique_ptr<ThumbnailPass> pass;

        explicit Rig(Rhi::Device& d) : device(d)
        {
            target = device.createOffscreenTarget({16, 16});
            Rhi::RenderTextureDesc desc;
            desc.extent = {16, 16};
            scene = device.createRenderTexture(desc);
            toneMap = std::make_unique<ToneMapPass>(device, *target);
            toneMap->setSource(*scene);
            pass = std::make_unique<ThumbnailPass>(device, toneMap->layout(), target->framesInFlight());
        }

        ~Rig() { device.waitIdle(); } // the GPU may still be on the last frame

        // One frame: the scene cleared to `light`, then the thumbnail for `frame`.
        void frame(float light, float stops, ToneMapper mapper, uint64_t frameNumber)
        {
            Rhi::CommandList* commands = target->beginFrame();
            REQUIRE(commands != nullptr);
            commands->beginRendering(*scene, {{light, light, light, 1.0f}, 1.0f});
            commands->endRendering();
            pass->record(*commands, toneMap->sceneBindings(false), stops, mapper, target->frameIndex(), frameNumber);
            commands->beginRendering({});
            commands->endRendering();
            target->endFrame();
        }
    };

} // namespace

TEST_CASE("the pass records its own small pass and a copy, and gives a frame's pixels once")
{
    Rhi::Null::NullDevice nullDevice;
    Rig rig(nullDevice);
    std::vector<uint8_t> pixels(thumbnailBytes, 7);

    CHECK_FALSE(rig.pass->collect(0, pixels).has_value()); // nothing recorded yet
    rig.frame(0.5f, 0.0f, ToneMapper::Linear, 40);
    CHECK(nullDevice.stats().copiesToBuffer == 1);

    const std::optional<uint64_t> frame = rig.pass->collect(0, pixels);
    REQUIRE(frame.has_value());
    CHECK(*frame == 40);
    CHECK_FALSE(rig.pass->collect(0, pixels).has_value()); // taken: the slot is empty until it is recorded again
}

TEST_CASE("each frame slot has its own buffer, so the next frame does not overwrite what was not read yet")
{
    Rhi::Null::NullDevice nullDevice;
    Rig rig(nullDevice);
    std::vector<uint8_t> pixels(thumbnailBytes);
    rig.frame(0.1f, 0.0f, ToneMapper::Linear, 1); // slot 0
    rig.frame(0.2f, 0.0f, ToneMapper::Linear, 2); // slot 1
    REQUIRE(rig.pass->collect(1, pixels).has_value());
    CHECK(*rig.pass->collect(0, pixels) == 1);
}

TEST_CASE("the pass refuses a slot it does not have, and a buffer of the wrong size is not read into")
{
    Rhi::Null::NullDevice nullDevice;
    Rig rig(nullDevice);
    Rhi::CommandList* commands = rig.target->beginFrame();
    REQUIRE(commands != nullptr);
    CHECK_THROWS_AS(rig.pass->record(*commands, rig.toneMap->sceneBindings(false), 0.0f, ToneMapper::Aces, 9, 1), std::out_of_range);
    rig.target->endFrame();
    std::vector<uint8_t> tooSmall(thumbnailBytes - 1);
    CHECK_FALSE(rig.pass->collect(0, tooSmall).has_value());
    CHECK_FALSE(rig.pass->collect(9, tooSmall).has_value());
}

TEST_CASE("on a real GPU the thumbnail of a flat scene is that light through the exposure and the curve, in sRGB, and it is read without waiting")
{
    REQUIRE_VULKAN_DEVICE(device);
    Rig rig(*device);
    struct Case {
        float light;
        float stops;
        ToneMapper mapper;
    };
    uint64_t frameNumber = 100;
    for (const Case& c : {Case{0.5f, 0.0f, ToneMapper::Linear}, Case{0.18f, 1.0f, ToneMapper::Aces}, Case{3.0f, 0.0f, ToneMapper::Reinhard}, Case{0.0f, 0.0f, ToneMapper::Neutral}}) {
        rig.frame(c.light, c.stops, c.mapper, ++frameNumber);
        rig.frame(c.light, c.stops, c.mapper, ++frameNumber); // the slot of the first comes round again: its frame has finished
        rig.frame(c.light, c.stops, c.mapper, ++frameNumber);
        rig.device.waitIdle(); // what the target's fence does when it gives the slot out again
        std::vector<uint8_t> pixels(thumbnailBytes);
        const uint32_t slot = rig.target->frameIndex(); // the slot the next frame would use is the one of the oldest unread frame
        const std::optional<uint64_t> got = rig.pass->collect(slot, pixels);
        REQUIRE(got.has_value());
        const float factor = exposureFactor(c.stops);
        const Vec3 expected = toneMap({c.light * factor, c.light * factor, c.light * factor}, c.mapper);
        const double wanted = std::round(linearToSrgb(expected.x) * 255.0f);
        for (size_t cell = 0; cell < thumbnailBytes; cell += thumbnailChannels * 97) { // some cells of the grid, all alike
            INFO("curve " << static_cast<int>(c.mapper) << ", light " << c.light << ", cell " << cell / thumbnailChannels);
            CHECK(std::abs(static_cast<double>(pixels[cell]) - wanted) <= 2.0);
            CHECK(pixels[cell + 3] == 255);
        }
        std::vector<uint8_t> other(thumbnailBytes);
        (void)rig.pass->collect(1 - slot, other); // leave the other slot empty for the next round
    }
}

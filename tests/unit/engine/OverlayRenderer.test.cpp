// Tests of OverlayRenderer: the 2D pass that draws the developer overlay.
#include <doctest/doctest.h>

#include "engine/OverlayContent.hpp"
#include "engine/OverlayRenderer.hpp"
#include "rhi/null/NullDevice.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    struct Frame {
        Rhi::Null::NullDevice device;
        std::unique_ptr<Rhi::OffscreenTarget> target = device.createOffscreenTarget({200, 100});
        OverlayRenderer renderer{device, *target};
    };

} // namespace

TEST_CASE("the overlay renderer makes one blended pipeline and a vertex buffer for each frame in flight")
{
    Rhi::Null::NullDevice device;
    const auto target = device.createOffscreenTarget({200, 100});
    const Rhi::Null::NullStats before = device.stats();

    const OverlayRenderer renderer(device, *target);
    CHECK(device.stats().pipelines == before.pipelines + 1);
    CHECK(device.stats().blendedPipelines == before.blendedPipelines + 1);
    CHECK(device.stats().buffers == before.buffers + 1 + target->framesInFlight()); // one shared index buffer
}

TEST_CASE("the overlay font is baked at a size, kept while the size stays, and made again when it changes")
{
    Frame frame;
    const OverlayFont& first = frame.renderer.font(20);
    CHECK(first.pixelHeight() == 20);
    const size_t textures = frame.device.stats().textures;
    CHECK(&frame.renderer.font(20) == &first);                     // the same font, nothing uploaded again
    CHECK(frame.device.stats().textures == textures);

    CHECK(frame.renderer.font(30).pixelHeight() == 30);
    CHECK(frame.device.stats().textures == textures + 1);          // a new atlas
}

TEST_CASE("drawing records one indexed draw of six indices per rectangle")
{
    Frame frame;
    const OverlayFont& font = frame.renderer.font(16);
    OverlayBuilder builder;
    builder.rect(0, 0, 10, 10, {}, font);
    builder.text(0, 12, font, "ab", {});
    REQUIRE(builder.quadCount() == 3);

    Rhi::CommandList* commands = frame.target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering({{0, 0, 0, 1}, 1.0f});
    CHECK(frame.renderer.draw(*commands, frame.target->frameIndex(), frame.target->extent(), builder) == 3);
    commands->endRendering();
    frame.target->endFrame();

    CHECK(frame.device.stats().draws == 1);
    CHECK(frame.device.stats().indices == 18);
    CHECK(frame.device.stats().pushConstantBytes == 2 * sizeof(float)); // the size of the picture
}

TEST_CASE("nothing is drawn without rectangles or before a font exists")
{
    Frame frame;
    OverlayBuilder empty;
    Rhi::CommandList* commands = frame.target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering({{0, 0, 0, 1}, 1.0f});

    CHECK(frame.renderer.draw(*commands, 0, frame.target->extent(), empty) == 0);

    // Rectangles, but no font was ever asked for: the atlas does not exist yet, so there is nothing to draw with.
    const OverlayFont stray(16);
    OverlayBuilder builder;
    builder.rect(0, 0, 4, 4, {}, stray);
    CHECK(frame.renderer.draw(*commands, 0, frame.target->extent(), builder) == 0);

    commands->endRendering();
    frame.target->endFrame();
    CHECK(frame.device.stats().draws == 0);
}

TEST_CASE("more rectangles than the budget are left out, and a bad frame index draws nothing")
{
    Frame frame;
    const OverlayFont& font = frame.renderer.font(16);
    OverlayBuilder builder;
    for (uint32_t i = 0; i < OverlayRenderer::maxQuads + 10; ++i) builder.rect(0, 0, 1, 1, {}, font);

    Rhi::CommandList* commands = frame.target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering({{0, 0, 0, 1}, 1.0f});
    CHECK(frame.renderer.draw(*commands, 0, frame.target->extent(), builder) == OverlayRenderer::maxQuads);
    CHECK(frame.renderer.draw(*commands, 99, frame.target->extent(), builder) == 0);
    commands->endRendering();
    frame.target->endFrame();
}

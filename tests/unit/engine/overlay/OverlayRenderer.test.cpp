// Tests of OverlayRenderer: the 2D pass that draws the developer overlay.
#include <doctest/doctest.h>

#include "engine/overlay/OverlayContent.hpp"
#include "engine/overlay/OverlayRenderer.hpp"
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

TEST_CASE("fonts are put in one atlas, kept while the same ones are used, and the atlas is made again when a new one is needed")
{
    Frame frame;
    const OverlayFont small(20);
    frame.renderer.prepare({&small});
    CHECK(frame.renderer.atlasBuilds() == 1);
    const size_t textures = frame.device.stats().textures;

    frame.renderer.prepare({&small}); // the same font: nothing is uploaded again
    CHECK(frame.renderer.atlasBuilds() == 1);
    CHECK(frame.device.stats().textures == textures);

    const OverlayFont large(30);
    frame.renderer.prepare({&large});
    CHECK(frame.renderer.atlasBuilds() == 2);
    CHECK(frame.device.stats().textures == textures + 1); // a new atlas...

    // ...which still holds the small font as well, so using both again changes nothing.
    frame.renderer.prepare({&small, &large});
    CHECK(frame.renderer.atlasBuilds() == 2);
    const GlyphSheet smallSheet = frame.renderer.sheet(small);
    const GlyphSheet largeSheet = frame.renderer.sheet(large);
    REQUIRE(smallSheet.font == &small);
    REQUIRE(largeSheet.font == &large);
    CHECK(smallSheet.y != largeSheet.y); // the pictures are stacked, not on top of each other
    CHECK(smallSheet.width == largeSheet.width);
    CHECK(smallSheet.height >= static_cast<float>(small.atlas().height + large.atlas().height));
}

TEST_CASE("a font that is not in the atlas has no sheet, and a font that does not fit is left out")
{
    Frame frame;
    const OverlayFont stray(16);
    CHECK(frame.renderer.sheet(stray).font == nullptr);

    // Fonts too tall for the atlas together: the first ones that fit are drawn, the rest have no sheet.
    std::vector<std::unique_ptr<OverlayFont>> fonts;
    std::vector<const OverlayFont*> pointers;
    uint32_t total = 0;
    while (total <= OverlayRenderer::maxAtlasHeight) {
        fonts.push_back(std::make_unique<OverlayFont>(200 + static_cast<int>(fonts.size())));
        pointers.push_back(fonts.back().get());
        total += fonts.back()->atlas().height;
    }
    frame.renderer.prepare(pointers);
    CHECK(frame.renderer.sheet(*fonts.front()).font != nullptr);
    CHECK(frame.renderer.sheet(*fonts.back()).font == nullptr);
}

TEST_CASE("drawing records one indexed draw of six indices per rectangle")
{
    Frame frame;
    const OverlayFont font(16);
    frame.renderer.prepare({&font});
    const GlyphSheet sheet = frame.renderer.sheet(font);
    OverlayBuilder builder;
    builder.rect(0, 0, 10, 10, {}, sheet);
    builder.text(0, 12, sheet, "ab", {});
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
    const OverlayFont font(16);
    frame.renderer.prepare({&font});
    const GlyphSheet sheet = frame.renderer.sheet(font);
    OverlayBuilder builder;
    for (uint32_t i = 0; i < OverlayRenderer::maxQuads + 10; ++i) builder.rect(0, 0, 1, 1, {}, sheet);

    Rhi::CommandList* commands = frame.target->beginFrame();
    REQUIRE(commands != nullptr);
    commands->beginRendering({{0, 0, 0, 1}, 1.0f});
    CHECK(frame.renderer.draw(*commands, 0, frame.target->extent(), builder) == OverlayRenderer::maxQuads);
    CHECK(frame.renderer.draw(*commands, 99, frame.target->extent(), builder) == 0);
    commands->endRendering();
    frame.target->endFrame();
}

// Tests of RenderSettings.hpp: how the renderer draws, and how the engine's graphics settings become that.
#include <doctest/doctest.h>

#include "engine/frame/RenderSettings.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("the renderer's settings follow the graphics settings, one for one")
{
    GraphicsSettings graphics;
    graphics.msaa = 4;
    graphics.exposure = -1.5f;
    graphics.toneMapper = ToneMapper::Neutral;
    graphics.hdr = false;
    graphics.shadows = ShadowQuality::High;
    graphics.environment = false;

    const RenderSettings settings = renderSettingsFrom(graphics);
    CHECK(settings.samples == 4);
    CHECK(settings.exposureStops == doctest::Approx(-1.5f));
    CHECK(settings.toneMapper == ToneMapper::Neutral);
    CHECK_FALSE(settings.hdr);
    CHECK(settings.shadows == ShadowQuality::High);
    CHECK_FALSE(settings.environmentLighting);
}

TEST_CASE("the default graphics settings give the default render settings, apart from the shadows the engine turns on")
{
    const RenderSettings fromEngine = renderSettingsFrom(GraphicsSettings{});
    RenderSettings expected;
    expected.shadows = GraphicsSettings{}.shadows; // the engine starts with shadows at medium; the renderer on its own has none
    CHECK(fromEngine == expected);
}

TEST_CASE("two render settings are equal when every setting is")
{
    RenderSettings a;
    RenderSettings b;
    CHECK(a == b);
    b.hdr = false;
    CHECK_FALSE(a == b);
}

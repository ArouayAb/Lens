// Tests of SettingsController: limiting settings to the machine and putting them into the target, the window and the device.
#include <doctest/doctest.h>

#include <memory>
#include "backends/DeviceFactory.hpp"
#include "engine/AssetsImpl.hpp"
#include "engine/CapabilityProbe.hpp"
#include "engine/Renderer.hpp"
#include "engine/SettingsController.hpp"

using namespace Lens;
using namespace Lens::Internal;

namespace {

    // A null device with a window-like target (the null backend's target remembers its vsync mode and sample count), and no real window.
    struct Fixture {
        std::unique_ptr<Rhi::Device> device = Backends::createDevice(Rhi::BackendKind::Null, {});
        std::unique_ptr<Rhi::RenderTarget> target = device->createWindowTarget({});
        Capabilities capabilities = probeCapabilities(*device, target.get(), false);
        AssetsImpl assets{*device};
        Renderer renderer{*device, *target, assets}; // anti-aliasing belongs to the renderer

        std::unique_ptr<SettingsController> make(const EngineSettings& wanted)
        {
            auto controller = std::make_unique<SettingsController>(wanted, capabilities, *device, target.get(), nullptr);
            controller->setRenderer(&renderer);
            return controller;
        }
    };

} // namespace

TEST_CASE("settings that are asked for at the start are limited to the machine")
{
    Fixture fixture;
    EngineSettings wanted;
    wanted.graphics.anisotropy = 64.0f; // more than the device can do
    wanted.graphics.msaa = 3;           // not a sample count
    const auto controller = fixture.make(wanted);
    CHECK(controller->current().graphics.anisotropy == fixture.capabilities.maxAnisotropy);
    CHECK(controller->current().graphics.msaa == 2);
}

TEST_CASE("the controller keeps the capabilities it was given")
{
    Fixture fixture;
    const auto controller = fixture.make({});
    CHECK(controller->capabilities().maxAnisotropy == fixture.capabilities.maxAnisotropy);
    CHECK(controller->capabilities().msaaSamples == fixture.capabilities.msaaSamples);
}

TEST_CASE("nothing reaches the target or the renderer until putIntoEffect, and then vsync and anti-aliasing do")
{
    Fixture fixture;
    EngineSettings wanted;
    wanted.graphics.vsync = VsyncMode::LowLatency;
    wanted.graphics.msaa = 4;
    const auto controller = fixture.make(wanted);
    CHECK(fixture.target->vsync() == Rhi::VsyncMode::On); // the target's own default
    CHECK(fixture.renderer.settings().samples == 1);

    controller->putIntoEffect();
    CHECK(fixture.target->vsync() == Rhi::VsyncMode::LowLatency);
    CHECK(fixture.renderer.settings().samples == 4);
}

TEST_CASE("applying settings changes the target and the renderer, limits what the machine cannot do, and says so")
{
    Fixture fixture;
    const auto controller = fixture.make({});
    controller->putIntoEffect();

    EngineSettings wanted = controller->current();
    wanted.graphics.vsync = VsyncMode::Off;
    wanted.graphics.msaa = 8;
    ApplyResult result = controller->apply(wanted);
    CHECK(result.applied);
    CHECK_FALSE(result.adjusted);
    CHECK(controller->current().graphics.vsync == VsyncMode::Off);
    CHECK(fixture.target->vsync() == Rhi::VsyncMode::Off);
    CHECK(fixture.renderer.settings().samples == 8);

    wanted.graphics.anisotropy = 999.0f;
    wanted.graphics.msaa = 3;
    result = controller->apply(wanted);
    CHECK(result.applied);
    CHECK(result.adjusted);
    CHECK(controller->current().graphics.anisotropy == fixture.capabilities.maxAnisotropy);
    CHECK(controller->current().graphics.msaa == 2);
    CHECK(fixture.renderer.settings().samples == 2);
}

TEST_CASE("the exposure and the tone mapper reach the renderer with putIntoEffect and with apply")
{
    Fixture fixture;
    EngineSettings wanted;
    wanted.graphics.exposure = 1.0f;
    wanted.graphics.toneMapper = ToneMapper::Reinhard;
    const auto controller = fixture.make(wanted);
    CHECK(fixture.renderer.settings().exposureStops == 0.0f);                 // the renderer's own defaults, until the settings are put into effect
    CHECK(fixture.renderer.settings().toneMapper == ToneMapper::Aces);

    controller->putIntoEffect();
    CHECK(fixture.renderer.settings().exposureStops == 1.0f);
    CHECK(fixture.renderer.settings().toneMapper == ToneMapper::Reinhard);

    wanted.graphics.exposure = -2.0f;
    wanted.graphics.toneMapper = ToneMapper::Neutral;
    CHECK(controller->apply(wanted).applied);
    CHECK(fixture.renderer.settings().exposureStops == -2.0f);
    CHECK(fixture.renderer.settings().toneMapper == ToneMapper::Neutral);

    wanted.graphics.exposure = 99.0f; // limited before it gets there
    const ApplyResult result = controller->apply(wanted);
    CHECK(result.adjusted);
    CHECK(fixture.renderer.settings().exposureStops == maximumExposure);
}

TEST_CASE("the HDR switch reaches the renderer with putIntoEffect and with apply")
{
    Fixture fixture;
    EngineSettings wanted;
    wanted.graphics.hdr = false;
    const auto controller = fixture.make(wanted);
    CHECK(fixture.renderer.settings().hdr); // until the settings are put into effect
    controller->putIntoEffect();
    CHECK_FALSE(fixture.renderer.settings().hdr);

    wanted.graphics.hdr = true;
    CHECK(controller->apply(wanted).applied);
    CHECK(fixture.renderer.settings().hdr);
}

TEST_CASE("the shadow quality reaches the renderer with putIntoEffect and with apply")
{
    Fixture fixture;
    EngineSettings wanted;
    wanted.graphics.shadows = ShadowQuality::High;
    const auto controller = fixture.make(wanted);
    CHECK(fixture.renderer.settings().shadows == ShadowQuality::Off); // the renderer's own default, until the settings are put into effect
    controller->putIntoEffect();
    CHECK(fixture.renderer.settings().shadows == ShadowQuality::High);

    wanted.graphics.shadows = ShadowQuality::Low;
    CHECK(controller->apply(wanted).applied);
    CHECK(fixture.renderer.settings().shadows == ShadowQuality::Low);
}

TEST_CASE("the environment switch reaches the renderer with putIntoEffect and with apply")
{
    Fixture fixture;
    EngineSettings wanted;
    wanted.graphics.environment = false;
    const auto controller = fixture.make(wanted);
    controller->putIntoEffect();
    CHECK_FALSE(fixture.renderer.settings().environmentLighting);

    wanted.graphics.environment = true;
    CHECK(controller->apply(wanted).applied);
    CHECK(fixture.renderer.settings().environmentLighting);
}

TEST_CASE("applying the settings that are already current changes nothing")
{
    Fixture fixture;
    const auto controller = fixture.make({});
    controller->putIntoEffect();
    const EngineSettings before = controller->current();
    const ApplyResult result = controller->apply(before);
    CHECK(result.applied);
    CHECK_FALSE(result.adjusted);
    CHECK(controller->current().graphics.msaa == before.graphics.msaa);
    CHECK(controller->current().graphics.vsync == before.graphics.vsync);
}

TEST_CASE("the window mode setting follows the window when the player changes it")
{
    Fixture fixture;
    const auto controller = fixture.make({});
    controller->adoptWindowMode(WindowMode::Fullscreen);
    CHECK(controller->current().graphics.windowMode == WindowMode::Fullscreen);
    controller->adoptWindowMode(WindowMode::Windowed);
    CHECK(controller->current().graphics.windowMode == WindowMode::Windowed);
}

TEST_CASE("the overlay key flips the overlay setting, and nothing else")
{
    Fixture fixture;
    const auto controller = fixture.make({});
    const EngineSettings before = controller->current();
    controller->toggleOverlay();
    CHECK(controller->current().developer.overlay == !before.developer.overlay);
    CHECK(controller->current().developer.enabled == before.developer.enabled);
    CHECK(controller->current().graphics.msaa == before.graphics.msaa);
    controller->toggleOverlay();
    CHECK(controller->current().developer.overlay == before.developer.overlay);
}

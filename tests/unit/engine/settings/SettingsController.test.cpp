// Tests of SettingsController: limiting settings to the machine and putting them into the target, the window and the device.
#include <doctest/doctest.h>

#include <memory>
#include "backends/DeviceFactory.hpp"
#include "engine/assets/AssetsImpl.hpp"
#include "engine/runtime/CapabilityProbe.hpp"
#include "engine/render/Renderer.hpp"
#include "engine/settings/SettingsController.hpp"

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

// --- With a window and a renderer that are only what the controller needs of them -------------------------------------

namespace {

    // A window that remembers what it was told, so the window logic of the controller can be seen without a screen.
    class FakeWindow final : public Window {
    public:
        SizeI size() const override { return size_; }
        SizeI framebufferSize() const override { return size_; }
        float contentScale() const override { return 1.0f; }
        void setTitle(const char*) override {}
        const char* title() const override { return ""; }
        void resize(SizeI size) override { size_ = size; ++resizes; }
        void setMode(WindowMode mode) override { mode_ = mode; ++modeChanges; }
        WindowMode mode() const override { return mode_; }
        void requestClose() override {}
        bool closeRequested() const override { return false; }
        void setCursorCaptured(bool) override {}

        int resizes{0};
        int modeChanges{0};

    private:
        SizeI size_{1280, 720};
        WindowMode mode_{WindowMode::Windowed};
    };

    // A renderer that remembers its settings, and can refuse them.
    class FakeRenderer final : public RenderSettingsSink {
    public:
        void setSettings(const RenderSettings& settings) override
        {
            if (refuse) throw std::invalid_argument("refused");
            last = settings;
            ++calls;
        }
        RenderSettings last;
        int calls{0};
        bool refuse{false};
    };

    // The capabilities of a machine with a window that can do every mode (the fixture's null device has none of them).
    Capabilities windowedCapabilities(const Capabilities& base)
    {
        Capabilities capabilities = base;
        capabilities.windowModes = 0b111;
        return capabilities;
    }

} // namespace

TEST_CASE("the window is put into its mode and size when the settings are put into effect")
{
    Fixture fixture;
    FakeWindow window;
    EngineSettings wanted;
    wanted.graphics.windowSize = {800, 600};
    SettingsController controller(wanted, windowedCapabilities(fixture.capabilities), *fixture.device, fixture.target.get(), &window);

    controller.putIntoEffect();
    CHECK(window.modeChanges == 1);
    CHECK(window.size() == SizeI{800, 600});
}

TEST_CASE("changing only the window size resizes the window and leaves its mode alone, and a size that did not change does nothing")
{
    Fixture fixture;
    FakeWindow window;
    SettingsController controller({}, windowedCapabilities(fixture.capabilities), *fixture.device, fixture.target.get(), &window);
    controller.putIntoEffect();
    const int modeChanges = window.modeChanges;
    const int resizes = window.resizes;

    EngineSettings wanted = controller.current();
    wanted.graphics.windowSize = {1024, 768};
    CHECK(controller.apply(wanted).applied);
    CHECK(window.size() == SizeI{1024, 768});
    CHECK(window.resizes == resizes + 1);
    CHECK(window.modeChanges == modeChanges);

    CHECK(controller.apply(wanted).applied); // the same again
    CHECK(window.resizes == resizes + 1);
}

TEST_CASE("a size asked for while the window is not windowed is the size it has when it is windowed again")
{
    Fixture fixture;
    FakeWindow window;
    SettingsController controller({}, windowedCapabilities(fixture.capabilities), *fixture.device, fixture.target.get(), &window);
    controller.putIntoEffect();
    const int resizes = window.resizes;

    EngineSettings wanted = controller.current();
    wanted.graphics.windowMode = WindowMode::Borderless;
    wanted.graphics.windowSize = {640, 480}; // changes too, but the window is not windowed any more: it keeps the size for later
    CHECK(controller.apply(wanted).applied);
    CHECK(window.mode() == WindowMode::Borderless);
    CHECK(window.resizes == resizes + 1);

    wanted.graphics.windowMode = WindowMode::Windowed;
    CHECK(controller.apply(wanted).applied);
    CHECK(window.mode() == WindowMode::Windowed);
    CHECK(window.size() == SizeI{640, 480}); // back to windowed: the size that was asked for meanwhile
}

TEST_CASE("the renderer is given all its settings in one call, with each change")
{
    Fixture fixture;
    FakeRenderer renderer;
    SettingsController controller({}, fixture.capabilities, *fixture.device, fixture.target.get(), nullptr);
    controller.setRenderer(&renderer);

    controller.putIntoEffect();
    CHECK(renderer.calls == 1);

    EngineSettings wanted = controller.current();
    wanted.graphics.exposure = 1.5f;
    wanted.graphics.hdr = false;
    CHECK(controller.apply(wanted).applied);
    CHECK(renderer.calls == 2);
    CHECK(renderer.last == renderSettingsFrom(controller.current().graphics));
    CHECK(renderer.last.exposureStops == doctest::Approx(1.5f));
    CHECK_FALSE(renderer.last.hdr);
}

TEST_CASE("when the renderer refuses the settings, the ones in force stay as they were")
{
    Fixture fixture;
    FakeRenderer renderer;
    SettingsController controller({}, fixture.capabilities, *fixture.device, fixture.target.get(), nullptr);
    controller.setRenderer(&renderer);
    controller.putIntoEffect();
    const float exposureBefore = controller.current().graphics.exposure;

    renderer.refuse = true;
    EngineSettings wanted = controller.current();
    wanted.graphics.exposure = 3.0f;
    CHECK_THROWS_AS(static_cast<void>(controller.apply(wanted)), std::invalid_argument);
    CHECK(controller.current().graphics.exposure == exposureBefore);
}

TEST_CASE("a controller without a window or a renderer (a headless engine) puts settings into effect without them")
{
    Fixture fixture;
    SettingsController controller({}, fixture.capabilities, *fixture.device, nullptr, nullptr);
    CHECK_NOTHROW(controller.putIntoEffect());

    EngineSettings wanted = controller.current();
    wanted.graphics.windowMode = WindowMode::Borderless;
    CHECK(controller.apply(wanted).applied);
}

TEST_CASE("the mouse and gamepad settings reach the input and the actions, at the start and with each change")
{
    Fixture fixture;
    InputImpl input;
    ActionsImpl actions(input);
    const ActionHandle lookY = actions.define("look_y", ActionKind::Axis, "Look", {{MouseAxis::MoveY, 1.0f}});

    EngineSettings wanted;
    wanted.input.gamepadDeadZone = 0.3f;
    wanted.input.mouseSensitivity = 2.0f;
    wanted.input.invertY = true;
    const auto controller = fixture.make(wanted);
    controller->setInput(&input, &actions);
    controller->putIntoEffect();
    CHECK(input.gamepadDeadZone() == doctest::Approx(0.3f));
    input.cursorEvent(0.0, 0.0);
    input.newFrame();
    input.cursorEvent(0.0, 5.0);
    actions.update();
    CHECK(actions.value(lookY) == doctest::Approx(-10.0f)); // 5 pixels down, twice as sensitive, turned over

    wanted.input.gamepadDeadZone = 0.05f;
    wanted.input.mouseSensitivity = 1.0f;
    wanted.input.invertY = false;
    CHECK(controller->apply(wanted).applied);
    CHECK(input.gamepadDeadZone() == doctest::Approx(0.05f));
    actions.update();
    CHECK(actions.value(lookY) == doctest::Approx(5.0f));

    wanted.input.gamepadDeadZone = 50.0f; // limited, and the limited value is the one in effect
    const ApplyResult result = controller->apply(wanted);
    CHECK(result.adjusted);
    CHECK(input.gamepadDeadZone() == doctest::Approx(maximumGamepadDeadZone));
    CHECK(controller->current().input.gamepadDeadZone == doctest::Approx(maximumGamepadDeadZone));
}

TEST_CASE("a controller without input or actions (tests) puts the other settings into effect all the same")
{
    Fixture fixture;
    EngineSettings wanted;
    wanted.input.mouseSensitivity = 3.0f;
    const auto controller = fixture.make(wanted);
    CHECK_NOTHROW(controller->putIntoEffect());
    CHECK(controller->apply(wanted).applied);
}

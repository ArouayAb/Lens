// Tests of VulkanWindowTarget: drawing into a window (a hidden one here).
#include <doctest/doctest.h>

#include "rhi/vulkan/VulkanDevice.hpp"
#include "WindowFixture.hpp"

using namespace Lens;
using namespace Lens::Rhi;
using namespace Lens::Internal;
using namespace LensTest;

namespace {

    // A Vulkan device made for a hidden window, and the target for it.
    struct Presenting {
        InputImpl input;
        std::unique_ptr<GlfwWindow> window;
        NativeWindow native;
        std::unique_ptr<Device> device;
        std::unique_ptr<RenderTarget> target;

        Presenting()
        {
            window = makeHiddenWindow(input, 320, 200);
            if (!window) throw std::runtime_error("no window");
            native.handle = window->handle();
            GlfwWindow* raw = window.get();
            native.framebufferSize = [raw] {
                const SizeI size = raw->framebufferSize();
                return Extent{static_cast<uint32_t>(size.width), static_cast<uint32_t>(size.height)};
            };
            device = Vulkan::createVulkanDevice({&native, true});
            target = device->createWindowTarget(native);
        }
        ~Presenting()
        {
            if (device) device->waitIdle();
            target.reset();
            device.reset();
            window.reset();
        }
    };

    std::unique_ptr<Presenting> makePresenting()
    {
        try {
            return std::make_unique<Presenting>();
        } catch (const std::exception&) {
            return nullptr;
        }
    }

} // namespace

#define REQUIRE_PRESENTING(name)                                           \
    auto name = makePresenting();                                          \
    if (!(name)) {                                                         \
        MESSAGE("No display and GPU to present to, test skipped");         \
        return;                                                            \
    }

TEST_CASE("a window target has the size of the window's picture, two frames in flight and the formats of a window")
{
    REQUIRE_PRESENTING(world);
    const RenderTarget& target = *world->target;
    CHECK(target.extent().width == static_cast<uint32_t>(world->window->framebufferSize().width));
    CHECK(target.extent().height == static_cast<uint32_t>(world->window->framebufferSize().height));
    CHECK(target.framesInFlight() == 2);
    CHECK(target.depthFormat() == Format::Depth32Float);
    CHECK(target.colorFormat() != Format::Undefined);
    CHECK(target.samples() == 1);
}

TEST_CASE("pacing: On is always there, and a mode the surface lacks stays On")
{
    REQUIRE_PRESENTING(world);
    RenderTarget& target = *world->target;
    CHECK((target.supportedVsyncModes() & vsyncBit(VsyncMode::On)) != 0);
    CHECK(target.vsync() == VsyncMode::On);

    for (const VsyncMode mode : {VsyncMode::Off, VsyncMode::LowLatency, VsyncMode::On}) {
        target.setVsync(mode);
        const bool offered = (target.supportedVsyncModes() & vsyncBit(mode)) != 0;
        CHECK(target.vsync() == (offered ? mode : VsyncMode::On));
    }
}

TEST_CASE("a sample count the GPU lacks is refused, and one it has takes effect with the next frame")
{
    REQUIRE_PRESENTING(world);
    RenderTarget& target = *world->target;
    CHECK_THROWS_AS(target.setSamples(3), std::invalid_argument);
    if ((world->device->sampleCounts() & 4u) == 0) {
        MESSAGE("No 4 samples on this GPU: only the refusal was checked");
        return;
    }
    target.setSamples(4);
    CHECK(target.samples() == 4);
    CommandList* commands = target.beginFrame();
    if (commands != nullptr) {
        commands->beginRendering({{0, 0, 0, 1}, 1.0f});
        commands->endRendering();
        target.endFrame();
    }
    target.setSamples(1);
}

TEST_CASE("frames can be drawn and presented one after the other, and the frame index moves on")
{
    REQUIRE_PRESENTING(world);
    RenderTarget& target = *world->target;
    int drawn = 0;
    for (int frame = 0; frame < 6; ++frame) {
        world->window->pollEvents();
        CommandList* commands = target.beginFrame();
        if (commands == nullptr) continue; // nothing can be drawn right now: that is allowed
        commands->beginRegion("Frame");
        commands->beginRendering({{0.1f, 0.2f, 0.3f, 1.0f}, 1.0f});
        commands->endRendering();
        commands->endRegion();
        target.endFrame();
        ++drawn;
    }
    CHECK(drawn > 0);
    CHECK(target.frameIndex() < target.framesInFlight());
}

TEST_CASE("the picture follows the size of the window")
{
    REQUIRE_PRESENTING(world);
    RenderTarget& target = *world->target;
    world->window->resize({480, 360});
    world->window->pollEvents();
    for (int attempt = 0; attempt < 4; ++attempt) { // the swapchain is rebuilt at the start of a frame that notices the change
        if (CommandList* commands = target.beginFrame()) {
            commands->beginRendering({{0, 0, 0, 1}, 1.0f});
            commands->endRendering();
            target.endFrame();
        }
    }
    CHECK(target.extent().width == static_cast<uint32_t>(world->window->framebufferSize().width));
}

// Tests of GpuTimer: measures how long regions of a frame take on the GPU, with timestamp queries.
#include <doctest/doctest.h>

#include "backends/DeviceFactory.hpp"
#include "engine/runtime/EngineImpl.hpp"
#include "engine/scene/SceneLoader.hpp"
#include "rhi/vulkan/commands/GpuTimer.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("a real GPU measures regions in milliseconds, and nothing is measured where it cannot")
{
    std::unique_ptr<Rhi::Device> device;
    try {
        device = Backends::createDevice(Rhi::BackendKind::Vulkan, {nullptr, true});
    } catch (const std::runtime_error& error) {
        MESSAGE("No usable Vulkan GPU, test skipped: ", error.what());
        return;
    }
    auto target = device->createOffscreenTarget({128, 72});
    AssetsImpl assets(*device);
    EntityTypeRegistry registry;
    registerBuiltinEntities(registry);
    SceneImpl scene(assets, registry);
    loadSceneFile(LENS_RESOURCE_DIR "/scenes/demo.json", scene, assets, registry);
    Renderer renderer(*device, *target, assets);

    CHECK(target->gpuTimings().empty()); // nothing has finished yet
    for (int frame = 0; frame < 6; ++frame) renderer.drawFrame(scene);
    device->waitIdle();
    for (int frame = 0; frame < 3; ++frame) renderer.drawFrame(scene); // the slots are read back when they come round again

    device->waitIdle(); // the last frames are still running: nothing may be destroyed under them
    const auto& timings = target->gpuTimings();
    if (timings.empty()) {
        MESSAGE("This GPU cannot take timestamps: nothing measured, which is allowed");
        return;
    }
    REQUIRE(timings.size() == 3);
    CHECK(timings[0].name == "Frame");
    CHECK(timings[1].name == "Scene");
    CHECK(timings[2].name == "Tone mapping");
    for (const Rhi::GpuTiming& timing : timings) {
        CHECK(timing.milliseconds >= 0.0);
        CHECK(timing.milliseconds < 1000.0); // a frame of this size does not take a second
    }
    CHECK(timings[0].milliseconds >= timings[1].milliseconds); // all of the frame is at least as long as a part of it
    MESSAGE("GPU: Frame ", timings[0].milliseconds, " ms, Scene ", timings[1].milliseconds, " ms");
}

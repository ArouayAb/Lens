// Tests of RenderTarget: what a target says when it does not have a feature (anti-aliasing, pacing, timings).
#include <doctest/doctest.h>

#include "rhi/RenderTarget.hpp"

using namespace Lens;
using namespace Lens::Rhi;

namespace {

    // The least a target must say. Everything else comes from the defaults of the interface.
    class MinimalTarget final : public OffscreenTarget {
    public:
        [[nodiscard]] Extent extent() const override { return {8, 8}; }
        [[nodiscard]] Format colorFormat() const override { return Format::Rgba8Srgb; }
        [[nodiscard]] Format depthFormat() const override { return Format::Depth32Float; }
        [[nodiscard]] uint32_t framesInFlight() const override { return 1; }
        [[nodiscard]] uint32_t frameIndex() const override { return 0; }
        [[nodiscard]] CommandList* beginFrame() override { return nullptr; }
        void endFrame() override {}
        [[nodiscard]] ImageData readback() override { return {}; }
    };

} // namespace

TEST_CASE("a target that does not say otherwise has no anti-aliasing and ignores a request for it")
{
    MinimalTarget target;
    CHECK(target.samples() == 1);
    target.setSamples(4);
    CHECK(target.samples() == 1);
}

TEST_CASE("a target that does not say otherwise is paced with vsync only, and ignores other modes")
{
    MinimalTarget target;
    CHECK(target.supportedVsyncModes() == vsyncBit(VsyncMode::On));
    CHECK(target.vsync() == VsyncMode::On);
    target.setVsync(VsyncMode::Off);
    CHECK(target.vsync() == VsyncMode::On);
}

TEST_CASE("a target that cannot time the GPU has no timings, and the same empty list every time")
{
    MinimalTarget target;
    CHECK(target.gpuTimings().empty());
    CHECK(&target.gpuTimings() == &target.gpuTimings());
}

TEST_CASE("a timing has a name and a time")
{
    const GpuTiming timing{"Scene", 1.5};
    CHECK(timing.name == "Scene");
    CHECK(timing.milliseconds == 1.5);
    CHECK(GpuTiming{}.milliseconds == 0.0);
}

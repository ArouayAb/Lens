// Tests of CapabilityProbe: what the machine can do, in the public terms of Capabilities.
#include <doctest/doctest.h>

#include <memory>
#include "backends/DeviceFactory.hpp"
#include "engine/runtime/CapabilityProbe.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("the rendering interface's vsync modes are mapped to the public ones, mode by mode")
{
    CHECK(vsyncModesFromRhi(0) == 0);
    CHECK(vsyncModesFromRhi(Rhi::vsyncBit(Rhi::VsyncMode::Off)) == (1u << static_cast<uint32_t>(VsyncMode::Off)));
    CHECK(vsyncModesFromRhi(Rhi::vsyncBit(Rhi::VsyncMode::On)) == (1u << static_cast<uint32_t>(VsyncMode::On)));
    CHECK(vsyncModesFromRhi(Rhi::vsyncBit(Rhi::VsyncMode::LowLatency)) == (1u << static_cast<uint32_t>(VsyncMode::LowLatency)));
    const uint32_t all = Rhi::vsyncBit(Rhi::VsyncMode::Off) | Rhi::vsyncBit(Rhi::VsyncMode::On) | Rhi::vsyncBit(Rhi::VsyncMode::LowLatency);
    CHECK(vsyncModesFromRhi(all) == 0b111);
}

TEST_CASE("without a window the probe offers no window mode, and vsync only as On")
{
    const auto device = Backends::createDevice(Rhi::BackendKind::Null, {});
    const Capabilities capabilities = probeCapabilities(*device, nullptr, false);
    CHECK(capabilities.windowModes == 0);
    CHECK(capabilities.vsyncModes == (1u << static_cast<uint32_t>(VsyncMode::On)));
    CHECK_FALSE(capabilities.supports(VsyncMode::Off));
}

TEST_CASE("the probe reports the device's anisotropy limit and anti-aliasing counts")
{
    const auto device = Backends::createDevice(Rhi::BackendKind::Null, {});
    const Capabilities capabilities = probeCapabilities(*device, nullptr, false);
    CHECK(capabilities.maxAnisotropy == device->maxAnisotropy());
    CHECK(capabilities.maxAnisotropy >= 1.0f);
    CHECK(capabilities.msaaSamples == device->sampleCounts());
    CHECK(capabilities.supportsMsaa(8));
}

TEST_CASE("with a window every window mode is offered, and the target says which vsync modes it has")
{
    const auto device = Backends::createDevice(Rhi::BackendKind::Null, {});
    const auto target = device->createOffscreenTarget({16, 16});
    const Capabilities capabilities = probeCapabilities(*device, target.get(), true);
    CHECK(capabilities.supports(WindowMode::Windowed));
    CHECK(capabilities.supports(WindowMode::Borderless));
    CHECK(capabilities.supports(WindowMode::Fullscreen));
    CHECK(capabilities.vsyncModes == vsyncModesFromRhi(target->supportedVsyncModes()));
}

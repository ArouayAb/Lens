// Tests of DeviceFactory: choosing the graphics backend.
#include <doctest/doctest.h>

#include <stdexcept>
#include <string>
#include "backends/DeviceFactory.hpp"
#include "process/ScopedEnvironment.hpp"

using namespace Lens;
using namespace Lens::Backends;
using namespace LensTest;

TEST_CASE("the null backend is always available and says what it is")
{
    const auto device = createDevice(Rhi::BackendKind::Null, {});
    REQUIRE(device != nullptr);
    CHECK(device->name() == "Null device");
}

TEST_CASE("the Vulkan backend is created where there is a GPU, and refused with a reason where there is none")
{
    try {
        const auto device = createDevice(Rhi::BackendKind::Vulkan, {});
        REQUIRE(device != nullptr);
        CHECK_FALSE(device->name().empty());
    } catch (const std::exception& error) {
        MESSAGE("No usable Vulkan GPU, only the refusal is checked: ", error.what());
        CHECK(std::string(error.what()).size() > 0);
    }
}

TEST_CASE("a backend that does not exist is refused")
{
    CHECK_THROWS_AS(static_cast<void>(createDevice(static_cast<Rhi::BackendKind>(99), {})), std::invalid_argument);
}

TEST_CASE("the backend can be chosen with the LENS_BACKEND environment variable")
{
    {
        const ScopedEnvironment unset("LENS_BACKEND", nullptr);
        CHECK(backendFromEnvironment() == Rhi::BackendKind::Vulkan); // the default
    }
    {
        const ScopedEnvironment vulkan("LENS_BACKEND", "vulkan");
        CHECK(backendFromEnvironment() == Rhi::BackendKind::Vulkan);
    }
    {
        const ScopedEnvironment null("LENS_BACKEND", "null");
        CHECK(backendFromEnvironment() == Rhi::BackendKind::Null);
    }
    {
        const ScopedEnvironment unknown("LENS_BACKEND", "directx");
        CHECK_THROWS_WITH_AS(static_cast<void>(backendFromEnvironment()), doctest::Contains("directx"), std::invalid_argument);
    }
}

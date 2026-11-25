// End-to-end: the programs that open a window and use the GPU. They run themselves with scripted keys (the window modes briefly fill the screen),
// and any message of the validation layer fails them. Only built with -DLENS_E2E_WINDOWS=ON (they need a display and a GPU, and flash the screen).
#include <doctest/doctest.h>

#include "Programs.hpp"

using namespace LensTest;

TEST_CASE("the testbed goes through all its settings keys")
{
    const ProcessResult result = runProcess(Programs::textures, {"--selftest"});
    INFO(result.output);
    REQUIRE(result.started);
    CHECK(result.exitCode == 0);
    CHECK(matches(result.output, "Selftest finished"));
    CHECK_FALSE(Programs::hasValidationMessage(result.output));
}

TEST_CASE("Collector goes through all its settings keys")
{
    const ProcessResult result = runProcess(Programs::collector, {"--selftest"});
    INFO(result.output);
    REQUIRE(result.started);
    CHECK(result.exitCode == 0);
    CHECK(matches(result.output, "Collector \\|"));
    CHECK(matches(result.output, "Window title: "));
    CHECK_FALSE(Programs::hasValidationMessage(result.output));
}

TEST_CASE("the demo resizes its window and the swapchain follows")
{
    const ProcessResult result = runProcess(Programs::demo, {"--selftest"});
    INFO(result.output);
    REQUIRE(result.started);
    CHECK(result.exitCode == 0);
    CHECK(matches(result.output, "Swapchain recreated")); // the resize reached the swapchain
    CHECK(matches(result.output, "Selftest finished"));
    CHECK_FALSE(Programs::hasValidationMessage(result.output));
}

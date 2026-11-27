// Tests of BackendSelector: turning the backend a game asked for into a device.
#include <doctest/doctest.h>

#include <exception>
#include <iostream>
#include <sstream>
#include <string>
#include "backends/BackendSelector.hpp"

using namespace Lens;
using namespace Lens::Backends;

TEST_CASE("asking for the null backend gives the null device and says so")
{
    const BackendChoice choice = selectBackend(Backend::Null, {});
    REQUIRE(choice.device != nullptr);
    CHECK(choice.backend == Backend::Null);
    CHECK(choice.device->name() == "Null device");
}

TEST_CASE("asking for Vulkan gives a Vulkan device, or refuses with a reason where there is no GPU")
{
    try {
        const BackendChoice choice = selectBackend(Backend::Vulkan, {});
        REQUIRE(choice.device != nullptr);
        CHECK(choice.backend == Backend::Vulkan);
        CHECK_FALSE(choice.device->name().empty());
    } catch (const std::exception& error) {
        MESSAGE("No usable Vulkan GPU, only the refusal is checked: ", error.what());
        CHECK(std::string(error.what()).size() > 0);
    }
}

TEST_CASE("Auto never fails: it is Vulkan where that works, and the null backend (with a note) where it does not")
{
    std::ostringstream note;
    std::streambuf* const old = std::clog.rdbuf(note.rdbuf());
    BackendChoice choice;
    try {
        choice = selectBackend(Backend::Auto, {});
    } catch (...) {
        std::clog.rdbuf(old);
        FAIL("Auto must fall back instead of throwing");
    }
    std::clog.rdbuf(old);

    REQUIRE(choice.device != nullptr);
    CHECK(choice.backend != Backend::Auto); // the backend that was actually chosen
    if (choice.backend == Backend::Null) {
        CHECK(choice.device->name() == "Null device");
        CHECK(note.str().find("Vulkan is not available") != std::string::npos);
    } else {
        CHECK(choice.backend == Backend::Vulkan);
        CHECK(note.str().empty());
    }
}

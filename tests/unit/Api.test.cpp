// Tests of Api.cpp: the version and the last error that the library reports.
#include <doctest/doctest.h>

#include <string>
#include <thread>
#include <lens/Api.hpp>
#include "util/diagnostics/Errors.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("the version is the one of the headers")
{
    const std::string expected = std::to_string(LENS_VERSION_MAJOR) + "." + std::to_string(LENS_VERSION_MINOR) + "." + std::to_string(LENS_VERSION_PATCH);
    CHECK(std::string(version()) == expected);
}

TEST_CASE("the last error is what was set, per thread, and an empty text when nothing failed")
{
    setLastError("something failed");
    CHECK(std::string(lastError()) == "something failed");

    std::string seenByOtherThread = "not set";
    std::thread other([&] {
        seenByOtherThread = lastError(); // a new thread starts with no error
        setLastError("only in the other thread");
    });
    other.join();
    CHECK(seenByOtherThread.empty());
    CHECK(std::string(lastError()) == "something failed");

    setLastError("");
    CHECK(std::string(lastError()).empty());
}

// Tests of Errors.hpp: how failures leave the library (as a fallback value and a message, never as an exception).
#include <doctest/doctest.h>

#include <stdexcept>
#include <string>
#include <lens/Api.hpp>
#include "util/diagnostics/Errors.hpp"

using namespace Lens;
using namespace Lens::Internal;

TEST_CASE("guarded returns the result of a body that works, and leaves the last error alone")
{
    setLastError("older");
    CHECK(guarded(-1, [] { return 7; }) == 7);
    CHECK(std::string(lastError()) == "older");
}

TEST_CASE("guarded turns an exception into the fallback and the message of the exception")
{
    setLastError("");
    CHECK(guarded(-1, []() -> int { throw std::runtime_error("it broke"); }) == -1);
    CHECK(std::string(lastError()) == "it broke");
}

TEST_CASE("guarded also catches things that are not exceptions of the standard library")
{
    setLastError("");
    CHECK(guarded(5, []() -> int { throw 42; }) == 5);
    CHECK(std::string(lastError()) == "unknown error");
}

TEST_CASE("guardedVoid runs the body, and swallows what it throws")
{
    int ran = 0;
    guardedVoid([&] { ++ran; });
    CHECK(ran == 1);

    setLastError("");
    guardedVoid([] { throw std::invalid_argument("bad argument"); });
    CHECK(std::string(lastError()) == "bad argument");

    setLastError("");
    guardedVoid([] { throw 1.5; });
    CHECK(std::string(lastError()) == "unknown error");
}

TEST_CASE("guarded works for results that are not trivial")
{
    const std::string result = guarded(std::string("fallback"), [] { return std::string("done"); });
    CHECK(result == "done");
    CHECK(guarded(std::string("fallback"), []() -> std::string { throw std::runtime_error("x"); }) == "fallback");
}

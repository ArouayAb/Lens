// Tests of Log.hpp: a line of the log costs nothing when nobody wants it. (The tests run with LENS_LOG=off, so only the console's warnings are on.)
#include <doctest/doctest.h>

#include <string>
#include "util/diagnostics/Log.hpp"

TEST_CASE("the values of a log line nobody wants are not worked out")
{
    int worked = 0;
    const auto value = [&worked] { return ++worked; };

    LENS_LOG(trace, "never written: {}", value());
    LENS_LOG(debug, "never written: {}", value());
    LENS_LOG(info, "never written: {}", value());

    CHECK(worked == 0);
}

TEST_CASE("a log line takes values of every kind a message needs")
{
    // Compiles in builds with and without logging (the text is checked against the values either way), and does not fail at run time.
    const std::string text = "a text";
    LENS_LOG(trace, "{} {} {} {:.2f} {}", text, text.c_str(), 3, 1.5, true);
    CHECK(true);
}

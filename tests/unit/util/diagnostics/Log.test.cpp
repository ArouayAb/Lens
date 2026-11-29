// Tests of Log.hpp: a line of the log costs nothing when nobody wants it. (The tests run with LENS_LOG=off, so only the console's warnings are on.)
#include <doctest/doctest.h>

#include <atomic>
#include <string>
#include <thread>
#include <utility>
#include <vector>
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

#if LENS_LOGGING

namespace {

    // Ends the tap when the test does, so that a failed check cannot leave one behind for the next.
    struct TapGuard {
        ~TapGuard() { Lens::Internal::Log::setTap({}, Lens::Internal::Log::Level::off); }
    };

} // namespace

TEST_CASE("a tap sees the lines of its level and above, whatever the file and the console want, and nothing below")
{
    using namespace Lens::Internal::Log;
    TapGuard guard;
    std::vector<std::pair<Level, std::string>> seen;
    setTap([&](Level level, std::string_view text) { seen.emplace_back(level, std::string(text)); }, Level::warn);
    LENS_LOG(info, "not for the tap {}", 1);
    LENS_LOG(warn, "a warning {}", 2);
    LENS_LOG(error, "an error {}", 3);
    REQUIRE(seen.size() == 2);
    CHECK(seen[0].first == Level::warn);
    CHECK(seen[0].second == "a warning 2");
    CHECK(seen[1].first == Level::error);
    CHECK(seen[1].second == "an error 3");
}

TEST_CASE("with a tap the line of its level is worked out, and without one it is not, and the lines below its level never are")
{
    using namespace Lens::Internal::Log;
    TapGuard guard;
    int worked = 0;
    const auto value = [&worked] { return ++worked; };
    setTap([](Level, std::string_view) {}, Level::error);
    LENS_LOG(error, "wanted {}", value());
    LENS_LOG(info, "unwanted {}", value());
    CHECK(worked == 1);
    CHECK(enabled(Level::error));
    setTap({}, Level::off); // ended
    CHECK_FALSE(enabled(Level::info));
}

TEST_CASE("a tap replaced is the only one called, and a tap may be written to from several threads")
{
    using namespace Lens::Internal::Log;
    TapGuard guard;
    int first = 0;
    std::atomic<int> second{0};
    setTap([&](Level, std::string_view) { ++first; }, Level::warn);
    setTap([&](Level, std::string_view) { ++second; }, Level::warn);
    std::vector<std::thread> writers;
    for (int i = 0; i < 4; ++i) writers.emplace_back([] { for (int line = 0; line < 100; ++line) LENS_LOG(warn, "from a thread {}", line); });
    for (std::thread& writer : writers) writer.join();
    CHECK(first == 0);
    CHECK(second == 400);
}

TEST_CASE("a tap that ends itself inside its call does not hang or crash the writer")
{
    using namespace Lens::Internal::Log;
    TapGuard guard;
    int calls = 0;
    setTap([&](Level, std::string_view) { ++calls; setTap({}, Level::off); }, Level::warn);
    LENS_LOG(warn, "once");
    LENS_LOG(warn, "twice");
    CHECK(calls == 1);
}

#endif

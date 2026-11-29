// Tests of what the analyze and assert methods share about params: frames as text, the grid, the range, and the answers when there is nothing to look at.
#include <doctest/doctest.h>

#include "FakeThumbnails.hpp"
#include "zoom/server/analyze/AnalyzeParams.hpp"
#include "zoom/server/methods/Methods.hpp"
#include "zoom/server/protocol/Protocol.hpp"

using namespace Zoom;
using namespace ZoomTest;
using Json = nlohmann::json;

namespace {

    ErrorCode refusal(const std::function<void()>& call)
    {
        try {
            call();
        } catch (const MethodError& error) {
            return error.error().code;
        }
        return ErrorCode::Internal;
    }

    ThumbnailInfo info(uint64_t oldest, uint64_t newest)
    {
        ThumbnailInfo made;
        made.columns = 64;
        made.rows = 36;
        made.count = static_cast<size_t>(newest - oldest + 1);
        made.oldest = oldest;
        made.newest = newest;
        return made;
    }

} // namespace

TEST_CASE("a frame is read from text, and a missing one is none")
{
    CHECK(frameParam({{"from", "120"}}, "from") == 120);
    CHECK_FALSE(frameParam(Json::object(), "from").has_value());
    CHECK(frameParam({{"from", "18446744073709551615"}}, "from") == 18446744073709551615ull); // larger than a client's numbers can hold
    for (const char* bad : {"", "-1", "12x", "1.5", " 1", "99999999999999999999"}) {
        CAPTURE(bad);
        CHECK(refusal([&] { (void)frameParam({{"from", bad}}, "from"); }) == ErrorCode::BadParams);
    }
}

TEST_CASE("the grid is the thumbnail's own by default, may be coarser, and may not be finer")
{
    const ThumbnailInfo thumbnail = info(1, 10);
    CHECK(gridParam(Json::object(), thumbnail).columns == 64);
    CHECK(gridParam({{"grid", {{"columns", 8}, {"rows", 4}}}}, thumbnail).rows == 4);
    CHECK(gridParam({{"grid", {{"columns", 64}, {"rows", 36}}}}, thumbnail).columns == 64);
    CHECK(refusal([&] { (void)gridParam({{"grid", {{"columns", 65}, {"rows", 4}}}}, thumbnail); }) == ErrorCode::BadParams);
    CHECK(refusal([&] { (void)gridParam({{"grid", {{"columns", 4}, {"rows", 37}}}}, thumbnail); }) == ErrorCode::BadParams);
}

TEST_CASE("the range is all the frames remembered unless it says otherwise, and may not be empty")
{
    const ThumbnailInfo thumbnail = info(100, 200);
    Range range = rangeOf(Json::object(), thumbnail);
    CHECK(range.from == 100);
    CHECK(range.to == 200);
    range = rangeOf({{"from", "150"}}, thumbnail);
    CHECK(range.from == 150);
    CHECK(range.to == 200);
    range = rangeOf({{"from", "120"}, {"to", "130"}}, thumbnail);
    CHECK(range.to == 130);
    CHECK(refusal([&] { (void)rangeOf({{"from", "130"}, {"to", "120"}}, thumbnail); }) == ErrorCode::BadParams);
}

TEST_CASE("with nothing to look at the answer is unsupported, and says why or what to do")
{
    FakeThumbnails host;
    host.reason = "this engine draws nothing";
    try {
        (void)availableThumbnails(host);
        FAIL("should have been refused");
    } catch (const MethodError& error) {
        CHECK(error.error().code == ErrorCode::Unsupported);
        CHECK(std::string(error.what()) == "this engine draws nothing");
    }
    host.reason.clear();
    host.thumbnailsOn = false;
    try {
        (void)availableThumbnails(host);
        FAIL("should have been refused");
    } catch (const MethodError& error) {
        CHECK(std::string(error.what()).find("Watch") != std::string::npos);
    }
    host.thumbnailsOn = true;
    try {
        (void)availableThumbnails(host);
        FAIL("should have been refused");
    } catch (const MethodError& error) {
        CHECK(std::string(error.what()).find("session.step") != std::string::npos);
    }
    host.frames = makeThumbnails(4, 4, 1, 3, [](uint64_t, uint32_t, uint32_t) { return uint8_t{0}; });
    CHECK(availableThumbnails(host).count == 3);
}

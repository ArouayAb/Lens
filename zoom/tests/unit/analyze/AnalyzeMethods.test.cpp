// Tests of the analyze methods against a fake engine that remembers thumbnails: what is remembered, where and when the picture jumped, the difference of two frames, and the refusals with advice.
#include <doctest/doctest.h>

#include "FakeThumbnails.hpp"
#include "zoom/server/analyze/AnalyzeMethods.hpp"
#include "zoom/server/protocol/Protocol.hpp"
#include "zoom/server/protocol/Schema.hpp"

using namespace Zoom;
using namespace ZoomTest;
using Json = nlohmann::json;

namespace {

    struct Fixture {
        FakeThumbnails host;
        MethodTable table;

        // 64 by 36 cells, frames 100 to 160; a light turns on at frame 131 in the cell (20, 12) when `light` is set.
        explicit Fixture(bool light = true)
        {
            host.frames = makeThumbnails(64, 36, 100, 160, [light](uint64_t frame, uint32_t x, uint32_t y) { return static_cast<uint8_t>(light && frame >= 131 && x == 20 && y == 12 ? 220 : 30); });
            registerAnalyzeMethods(table, host);
        }

        HandlerResult call(const std::string& name, const Json& params = Json::object())
        {
            Request request;
            request.id = RequestId(1);
            request.method = name;
            request.params = params;
            CallContext context;
            return table.find(name)->handler(request, context);
        }
        MethodError refusal(const std::string& name, const Json& params = Json::object())
        {
            try {
                static_cast<void>(call(name, params));
            } catch (const MethodError& error) {
                return error;
            }
            FAIL("expected a refusal");
            return MethodError(ErrorCode::Internal, "");
        }
    };

} // namespace

TEST_CASE("the three analyze methods are registered, they only read, and their examples fit their schemas and the answers fit theirs")
{
    Fixture f;
    CHECK(f.table.list().size() == 3);
    for (const char* name : {"analyze.thumbnails", "analyze.temporal", "analyze.diff"}) {
        REQUIRE(f.table.find(name) != nullptr);
        CHECK(f.table.find(name)->info.role == Role::Observer);
    }
    const auto failures = checkExamples(f.table);
    for (const std::string& failure : failures) MESSAGE(failure);
    CHECK(failures.empty());
}

TEST_CASE("analyze.thumbnails says the grid, how many frames, the oldest and the newest, and whether thumbnails are being made")
{
    Fixture f;
    const Json result = f.call("analyze.thumbnails").result;
    CHECK(result["columns"] == 64);
    CHECK(result["rows"] == 36);
    CHECK(result["count"] == 61);
    CHECK(result["oldest"] == "100");
    CHECK(result["newest"] == "160");
    CHECK(result["on"] == true);
    f.host.thumbnailsOn = false;
    f.host.frames.frames.clear();
    f.host.frames.pixels.clear();
    const Json empty = f.call("analyze.thumbnails").result;
    CHECK(empty["count"] == 0);
    CHECK_FALSE(empty.contains("oldest"));
    CHECK(empty["on"] == false);
    f.host.reason = "no renderer";
    CHECK(f.refusal("analyze.thumbnails").error().code == ErrorCode::Unsupported);
}

TEST_CASE("analyze.temporal reports exactly the frame a light turned on, and its cell")
{
    Fixture f;
    const Json result = f.call("analyze.temporal", {{"threshold", 0.1}}).result;
    REQUIRE(result["jumpFrames"].size() == 1);
    CHECK(result["jumpFrames"][0]["frame"] == "131");
    CHECK(result["jumpFrames"][0]["cells"] == 1);
    REQUIRE(result["cells"].size() == 1);
    CHECK(result["cells"][0]["x"] == 20);
    CHECK(result["cells"][0]["y"] == 12);
    CHECK(result["cells"][0]["jumps"] == Json::array({"131"}));
    CHECK(result["truncated"] == false);
    CHECK(result["from"] == "100");
    CHECK(result["to"] == "160");
    CHECK(result["grid"] == Json({{"columns", 64}, {"rows", 36}}));
}

TEST_CASE("analyze.temporal looks only at the range asked, in a coarser grid if asked, and finds nothing in a steady picture")
{
    Fixture f;
    CHECK(f.call("analyze.temporal", {{"from", "100"}, {"to", "130"}}).result["cells"].empty()); // before the light
    CHECK(f.call("analyze.temporal", {{"from", "132"}}).result["cells"].empty());                // after it
    const Json coarse = f.call("analyze.temporal", {{"grid", {{"columns", 8}, {"rows", 4}}}, {"threshold", 0.01}}).result;
    REQUIRE(coarse["cells"].size() == 1);
    CHECK(coarse["cells"][0]["x"] == 2); // cell 20 of 64 is cell 2 of 8
    CHECK(coarse["cells"][0]["y"] == 1); // row 12 of 36 is row 1 of 4
    Fixture steady(false);
    CHECK(steady.call("analyze.temporal").result["cells"].empty());
}

TEST_CASE("a threshold above the change finds nothing, the default threshold finds the light")
{
    Fixture f;
    CHECK(f.call("analyze.temporal", {{"threshold", 0.9}}).result["cells"].empty());
    CHECK(f.call("analyze.temporal").result["threshold"] == doctest::Approx(0.05));
    CHECK(f.call("analyze.temporal").result["cells"].size() == 1);
}

TEST_CASE("analyze.temporal refuses a range that is wrong, a grid that is finer than the thumbnail, and when there is nothing to look at")
{
    Fixture f;
    CHECK(f.refusal("analyze.temporal", {{"from", "150"}, {"to", "120"}}).error().code == ErrorCode::BadParams);
    CHECK(f.refusal("analyze.temporal", {{"from", "abc"}}).error().code == ErrorCode::BadParams);
    CHECK(f.refusal("analyze.temporal", {{"grid", {{"columns", 65}, {"rows", 36}}}}).error().code == ErrorCode::BadParams);
    f.host.frames = {};
    f.host.thumbnailsOn = false;
    const MethodError none = f.refusal("analyze.temporal");
    CHECK(none.error().code == ErrorCode::Unsupported);
    CHECK(std::string(none.what()).find("Watch") != std::string::npos);
}

TEST_CASE("a range of frames the engine no longer remembers is empty, not an error")
{
    Fixture f;
    const Json result = f.call("analyze.temporal", {{"from", "1"}, {"to", "50"}}).result;
    CHECK(result["framesLooked"] == 0);
    CHECK(result["cells"].empty());
}

TEST_CASE("analyze.diff tells the region that changed between two frames, and by how much")
{
    Fixture f;
    const Json result = f.call("analyze.diff", {{"a", "100"}, {"b", "131"}}).result;
    REQUIRE(result["regions"].size() == 1);
    CHECK(result["regions"][0]["x"] == 20);
    CHECK(result["regions"][0]["y"] == 12);
    CHECK(result["regions"][0]["lumaChange"].get<double>() == doctest::Approx(190.0 / 255.0));
    CHECK(result["regionsOver"] == 1);
    CHECK(result["a"] == "100");
    CHECK(result["b"] == "131");
    CHECK(f.call("analyze.diff", {{"a", "131"}, {"b", "100"}}).result["regions"][0]["lumaChange"].get<double>() < 0);
    CHECK(f.call("analyze.diff", {{"a", "100"}, {"b", "130"}}).result["regions"].empty());
    CHECK(f.call("analyze.diff", {{"a", "100"}, {"b", "131"}, {"limit", 1}}).result["regions"].size() == 1);
}

TEST_CASE("analyze.diff refuses a frame that is not remembered, saying which, and a grid that is too fine")
{
    Fixture f;
    const MethodError missing = f.refusal("analyze.diff", {{"a", "100"}, {"b", "999"}});
    CHECK(missing.error().code == ErrorCode::BadParams);
    CHECK(std::string(missing.what()).find("999") != std::string::npos);
    CHECK(f.refusal("analyze.diff", {{"a", "5"}, {"b", "100"}}).error().code == ErrorCode::BadParams);
    CHECK(f.refusal("analyze.diff", {{"a", "100"}, {"b", "101"}, {"grid", {{"columns", 100}, {"rows", 36}}}}).error().code == ErrorCode::BadParams);
}

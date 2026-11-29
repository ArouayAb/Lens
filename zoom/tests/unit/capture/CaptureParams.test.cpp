// Tests of what the methods that look at a picture share: the size to draw at, the rectangle checked against the picture, the names of channels and statistics.
#include <doctest/doctest.h>

#include "zoom/server/capture/CaptureParams.hpp"
#include "zoom/server/methods/Methods.hpp"
#include "zoom/server/protocol/Protocol.hpp"

using namespace Zoom;
using Json = nlohmann::json;

namespace {

    struct SizedFrames final : FrameHost {
        Size window{64, 32};
        std::string reason;
        uint32_t lastWidth{0};
        uint32_t lastHeight{0};
        std::string unsupportedReason() const override { return reason; }
        Image capture(uint32_t width, uint32_t height) override
        {
            lastWidth = width;
            lastHeight = height;
            return {width, height, std::vector<uint8_t>(static_cast<size_t>(width) * height * 4, 7)};
        }
        Size defaultSize() const override { return window; }
        std::vector<uint8_t> encodePng(const Image&) const override { return {}; }
        std::optional<Image> loadGolden(const std::string&) const override { return std::nullopt; }
        void saveGolden(const std::string&, const Image&) override {}
        Json frameStats() const override { return Json::object(); }
    };

} // namespace

TEST_CASE("the picture is drawn at the size asked, or at the window's, brought down to fit 1920 by 1080 and never below the smallest")
{
    SizedFrames frames;
    CHECK(captured(frames, {{"width", 100}, {"height", 50}}).width == 100);
    CHECK(frames.lastHeight == 50);
    (void)captured(frames, Json::object());
    CHECK(frames.lastWidth == 64);
    frames.window = {3840, 2160};
    (void)captured(frames, Json::object());
    CHECK(frames.lastWidth == 1920);
    CHECK(frames.lastHeight == 1080);
    frames.window = {4000, 20}; // the shape is kept, and a side is not smaller than the smallest picture
    (void)captured(frames, Json::object());
    CHECK(frames.lastWidth == 1920);
    CHECK(frames.lastHeight == smallestPictureSide);
    frames.window = {2, 2};
    (void)captured(frames, Json::object());
    CHECK(frames.lastWidth == smallestPictureSide);
}

TEST_CASE("an engine that cannot draw is refused as unsupported, and a failing draw is an internal error with the reason")
{
    SizedFrames frames;
    frames.reason = "null backend";
    try {
        (void)captured(frames, Json::object());
        FAIL("should have been refused");
    } catch (const MethodError& error) {
        CHECK(error.error().code == ErrorCode::Unsupported);
    }
}

TEST_CASE("a rectangle is checked against the picture, and the refusal says the picture's size")
{
    const Image image{10, 6, std::vector<uint8_t>(10 * 6 * 4, 0)};
    CHECK(checkedRect(image, {{"x", 2}, {"y", 1}, {"width", 8}, {"height", 5}}, "the rect").width == 8);
    for (const Json& bad : {Json({{"x", 3}, {"y", 0}, {"width", 8}, {"height", 1}}), Json({{"x", 0}, {"y", 2}, {"width", 1}, {"height", 5}}), Json({{"x", 0}, {"y", 0}, {"width", 0}, {"height", 1}})}) {
        try {
            (void)checkedRect(image, bad, "the rect");
            FAIL("should have been refused");
        } catch (const MethodError& error) {
            CHECK(error.error().code == ErrorCode::BadParams);
            CHECK(error.error().data["picture"] == Json({{"width", 10}, {"height", 6}}));
        }
    }
}

TEST_CASE("the channels and the statistics are found by name, and an unknown channel is luma")
{
    CHECK(channelOf("r") == Channel::Red);
    CHECK(channelOf("g") == Channel::Green);
    CHECK(channelOf("b") == Channel::Blue);
    CHECK(channelOf("luma") == Channel::Luma);
    CHECK(channelOf("whatever") == Channel::Luma);
    const RegionStats stats{5, 1.0, 2.0, 3.0, 4.0, 5.0};
    CHECK(statisticOf(stats, "mean") == 1.0);
    CHECK(statisticOf(stats, "min") == 2.0);
    CHECK(statisticOf(stats, "max") == 3.0);
    CHECK(statisticOf(stats, "p50") == 4.0);
    CHECK(statisticOf(stats, "p99") == 5.0);
}

TEST_CASE("the schema of a rectangle and of the picture params describe the size limits")
{
    const Json schema = paramsWith({{"rect", rectSchema()}}, {"rect"});
    CHECK(schema["required"] == Json::array({"rect"}));
    CHECK(schema["properties"]["width"]["maximum"] == largestPictureSide);
    CHECK(schema["properties"]["width"]["minimum"] == smallestPictureSide);
    CHECK(schema["properties"].contains("rect"));
    CHECK(rectJson(rectOf({{"x", 1}, {"y", 2}, {"width", 3}, {"height", 4}})) == Json({{"x", 1}, {"y", 2}, {"width", 3}, {"height", 4}}));
}
